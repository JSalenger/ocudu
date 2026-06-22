// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_iio_device.h"
#include "helpers/iio_helper_functions.h"
#include "radio_iio_phy_device.h"
#include <regex>

using namespace ocudu;

/// [Implementation defined] Default RF port string when the user does not specify "tx_port" in the stream args.
static constexpr const char* iio_default_tx_port = "A";

/// [Implementation defined] Default RF port string when the user does not specify "rx_port" in the stream args.
static constexpr const char* iio_default_rx_port = "B_BALANCED";

/// \brief Extracts the value associated with \c key from a key=value(,key=value)* arguments string.
///
/// The validator already enforces the args format upstream, so this helper only needs to scan for the requested key.
/// Returns \c default_value when the key is not present.
static std::string extract_stream_arg(const std::string& args, const std::string& key, const std::string& default_value)
{
  if (args.empty()) {
    return default_value;
  }

  const std::regex arg_regex(key + R"(=([A-Za-z0-9_:./\-]+))");
  std::smatch      match;
  if (std::regex_search(args, match, arg_regex)) {
    return match[1].str();
  }
  return default_value;
}

/// Returns a default buffer size in samples for a given sampling rate in Hz.
static unsigned get_iio_default_buffer_size(double srate_Hz)
{
  // TODO: validate that the resulting number of samples is always meaningful.
  return static_cast<unsigned>(srate_Hz / 1000);
}

radio_iio_device::radio_iio_device(const iio_dev_config& config_, const iio_dev_dependencies& dependencies) :
  config(config_), logger(dependencies.logger)
{
  // Resolve the RF port identifiers from the per-stream args (fall back to AD936x defaults when absent).
  const std::string tx_port_id = extract_stream_arg(config.tx_stream_args, "tx_port", iio_default_tx_port);
  const std::string rx_port_id = extract_stream_arg(config.rx_stream_args, "rx_port", iio_default_rx_port);

  auto& phy = dependencies.phy_device;

  // Bandwidth and sampling rate are device-wide on the AD936x; program them once.
  // Note: in addition to the PHY side, each stream also programs the sampling rate on its streaming device.
  if (!phy.set_bandwidth(config.bw_Hz)) {
    logger.error("[IIO] Failed to apply analog bandwidth of {} Hz.", config.bw_Hz);
    return;
  }
  if (!phy.set_sampling_rate(config.srate_Hz)) {
    logger.error("[IIO] Failed to apply sampling rate of {} Hz.", config.srate_Hz);
    return;
  }

  // Apply the per-channel PHY parameters through the shared PHY wrapper.
  for (unsigned i = 0, e = config.tx_port_config.size(); i != e; ++i) {
    if (!tune_tx_phy_channel(config.tx_port_config[i], tx_port_id, phy)) {
      return;
    }
  }

  for (unsigned i = 0, e = config.rx_port_config.size(); i != e; ++i) {
    if (!tune_rx_phy_channel(config.rx_port_config[i], rx_port_id, phy)) {
      return;
    }
  }

  // Construct the TX stream.
  const radio_iio_tx_stream::stream_description  tx_desc{.srate_Hz     = config.srate_Hz,
                                                         .nof_tx_ports = config.tx_port_config.size(),
                                                         .tx_buffer_size = get_iio_default_buffer_size(config.srate_Hz)};
  const radio_iio_tx_stream::stream_dependencies tx_deps{.context    = dependencies.context,
                                                         .phy_device = dependencies.phy_device,
                                                         .notifier   = dependencies.notifier,
                                                         .logger     = dependencies.logger};
  tx_stream = create_iio_tx_stream(tx_desc, tx_deps);
  if (tx_stream == nullptr) {
    logger.error("[IIO] TX stream construction failed.");
    return;
  }

  // Construct the RX stream.
  const radio_iio_rx_stream::stream_description  rx_desc{.srate_Hz     = config.srate_Hz,
                                                         .nof_rx_ports = config.rx_port_config.size(),
                                                         .rx_buffer_size = get_iio_default_buffer_size(config.srate_Hz)};
  const radio_iio_rx_stream::stream_dependencies rx_deps{.context    = dependencies.context,
                                                         .phy_device = dependencies.phy_device,
                                                         .notifier   = dependencies.notifier,
                                                         .logger     = dependencies.logger};

  rx_stream = create_iio_rx_stream(rx_desc, rx_deps);
  if (rx_stream == nullptr) {
    logger.error("[IIO] RX stream construction failed.");
    return;
  }

  state.store(device_states::SUCCESSFUL_INIT);
}

bool radio_iio_device::is_successful() const
{
  return state.load() == device_states::SUCCESSFUL_INIT;
}

void radio_iio_device::stop()
{
  // TODO: request stop on tx_stream and rx_stream, then transition FSM to STOP.
}

bool radio_iio_device::tune_tx_phy_channel(const tx_port_params& tx_params,
                                           const std::string&    tx_port_id,
                                           radio_iio_phy_device& phy) const
{
  if (!phy.set_tx_port(tx_params.dev_channel_index, tx_port_id)) {
    logger.error("[IIO] Failed to select TX port '{}'.", tx_port_id);
    return false;
  }

  if (!phy.set_tx_gain(tx_params.dev_channel_index, tx_params.tx_gain_dB)) {
    logger.error("[IIO] Failed to apply TX gain of {} dB.", tx_params.tx_gain_dB);
    return false;
  }

  if (!phy.set_tx_lo_freq(tx_params.tx_freq_Hz)) {
    logger.error("[IIO] Failed to apply TX LO frequency of {} Hz.", tx_params.tx_freq_Hz);
    return false;
  }

  return true;
}

bool radio_iio_device::tune_rx_phy_channel(const rx_port_params& rx_params,
                                           const std::string&    rx_port_id,
                                           radio_iio_phy_device& phy) const
{
  if (!phy.set_rx_port(rx_params.dev_channel_index, rx_port_id)) {
    logger.error("[IIO] Failed to select RX port '{}'.", rx_port_id);
    return false;
  }

  if (!phy.set_rx_gain(rx_params.dev_channel_index, rx_params.rx_gain_dB)) {
    logger.error("[IIO] Failed to apply RX gain of {} dB.", rx_params.rx_gain_dB);
    return false;
  }

  if (!phy.set_rx_lo_freq(rx_params.rx_freq_Hz)) {
    logger.error("[IIO] Failed to apply RX LO frequency of {} Hz.", rx_params.rx_freq_Hz);
    return false;
  }

  return true;
}
