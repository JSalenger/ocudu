// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_iio_device.h"
#include "helpers/iio_helper_functions.h"
#include "radio_iio_phy_device.h"

using namespace ocudu;

/// Default number of buffers per second, i.e., each buffer spans one millisecond.
static constexpr double iio_default_nof_buffers_per_second = 1000;

/// Returns a default buffer size in samples for a given sampling rate in Hz.
static unsigned get_iio_default_buffer_size(double srate_Hz)
{
  // TODO: validate that the resulting number of samples is always meaningful.
  return static_cast<unsigned>(srate_Hz / iio_default_nof_buffers_per_second);
}

radio_iio_device::radio_iio_device(const iio_dev_config& config, const iio_dev_dependencies& dependencies) :
  logger(dependencies.logger)
{
  radio_iio_phy_device& phy = dependencies.phy_device;
  if (!configure_phy(phy, config)) {
    return;
  }

  std::string_view           rfic_type        = phy.get_rfic_type();
  std::optional<const char*> tx_streamer_name = get_iio_tx_streamer_name(rfic_type);
  std::optional<const char*> rx_streamer_name = get_iio_rx_streamer_name(rfic_type);
  if (!tx_streamer_name || !rx_streamer_name) {
    logger.error("[IIO] Unsupported RFIC type '{}'.", rfic_type);
    return;
  }

  const radio_iio_fpga_status_reader& fpga_status_reader = phy.get_fpga_status_reader();
  unsigned                            buffer_size        = get_iio_default_buffer_size(config.srate_Hz);

  // Construct the TX stream.
  tx_stream = create_iio_tx_stream(
      radio_iio_tx_stream::stream_description{.device_name            = *tx_streamer_name,
                                              .nof_tx_ports           = config.tx_port_config.size(),
                                              .tx_buffer_size         = buffer_size,
                                              .enable_metrics         = config.enable_metrics,
                                              .enable_block_alignment = config.enable_tx_block_alignment},
      radio_iio_tx_stream::stream_dependencies{.context            = dependencies.context,
                                               .fpga_status_reader = fpga_status_reader,
                                               .notifier           = dependencies.notifier,
                                               .logger             = dependencies.logger,
                                               .timeline           = timeline});
  if (tx_stream == nullptr) {
    logger.error("[IIO] TX stream construction failed.");
    return;
  }

  // Construct the RX stream.
  rx_stream = create_iio_rx_stream(
      radio_iio_rx_stream::stream_description{.device_name            = *rx_streamer_name,
                                              .nof_rx_ports           = config.rx_port_config.size(),
                                              .rx_buffer_size         = buffer_size,
                                              .enable_metrics         = config.enable_metrics,
                                              .enable_block_alignment = config.enable_rx_block_alignment},
      radio_iio_rx_stream::stream_dependencies{.context            = dependencies.context,
                                               .fpga_status_reader = fpga_status_reader,
                                               .notifier           = dependencies.notifier,
                                               .logger             = dependencies.logger,
                                               .timeline           = timeline});
  if (rx_stream == nullptr) {
    logger.error("[IIO] RX stream construction failed.");
    return;
  }

  state.store(device_states::successful_init);
}

bool radio_iio_device::is_successful() const
{
  return state.load() == device_states::successful_init;
}

void radio_iio_device::stop()
{
  auto expected = device_states::successful_init;
  if (!state.compare_exchange_strong(expected, device_states::stop)) {
    return;
  }

  // Each call blocks until the respective streaming device is fully stopped.
  tx_stream->stop();
  rx_stream->stop();
}

bool radio_iio_device::configure_phy(radio_iio_phy_device& phy, const iio_dev_config& config) const
{
  // Bandwidth and sampling rate are device-wide on the AD936x; program them once.
  if (!phy.set_bandwidth(config.bw_Hz)) {
    logger.error("[IIO] Failed to apply analog bandwidth of {} Hz.", config.bw_Hz);
    return false;
  }
  if (!phy.set_sampling_rate(config.srate_Hz)) {
    logger.error("[IIO] Failed to apply sampling rate of {} Hz.", config.srate_Hz);
    return false;
  }

  // Apply the per-channel PHY parameters through the shared PHY wrapper.
  // TX side.
  for (const tx_port_params& tx_params : config.tx_port_config) {
    if (!tune_tx_phy_channel(phy, tx_params)) {
      return false;
    }
  }
  // RX side.
  for (const rx_port_params& rx_params : config.rx_port_config) {
    if (!tune_rx_phy_channel(phy, rx_params)) {
      return false;
    }
  }

  return true;
}

bool radio_iio_device::tune_tx_phy_channel(radio_iio_phy_device& phy, const tx_port_params& tx_params) const
{
  if (!phy.set_tx_port(tx_params.dev_channel_index, tx_params.rf_port)) {
    logger.error("[IIO] Failed to select TX port '{}'.", tx_params.rf_port);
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

bool radio_iio_device::tune_rx_phy_channel(radio_iio_phy_device& phy, const rx_port_params& rx_params) const
{
  if (!phy.set_rx_port(rx_params.dev_channel_index, rx_params.rf_port)) {
    logger.error("[IIO] Failed to select RX port '{}'.", rx_params.rf_port);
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
