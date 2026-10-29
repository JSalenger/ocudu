// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_iio_device.h"
#include "helpers/iio_helper_functions.h"
#include "radio_iio_phy_device.h"

using namespace ocudu;

/// Returns a default buffer size in samples for a given sampling rate in Hz.
static unsigned get_iio_default_buffer_size(double srate_Hz)
{
  // TODO: validate that the resulting number of samples is always meaningful.
  return static_cast<unsigned>(srate_Hz / 1000);
}

radio_iio_device::radio_iio_device(const iio_dev_config& config_, const iio_dev_dependencies& dependencies) :
  config(config_), logger(dependencies.logger)
{
  auto& phy = dependencies.phy_device;

  // Bandwidth and sampling rate are device-wide on the AD936x; program them once.
  if (!phy.set_bandwidth(config.bw_Hz)) {
    logger.error("[IIO] Failed to apply analog bandwidth of {} Hz.", config.bw_Hz);
    return;
  }
  if (!phy.set_sampling_rate(config.srate_Hz)) {
    logger.error("[IIO] Failed to apply sampling rate of {} Hz.", config.srate_Hz);
    return;
  }

  // Apply the per-channel PHY parameters through the shared PHY wrapper.
  // TX side.
  for (const auto& tx_params : config.tx_port_config) {
    if (!tune_tx_phy_channel(tx_params, phy)) {
      return;
    }
  }
  // RX side.
  for (const auto& rx_params : config.rx_port_config) {
    if (!tune_rx_phy_channel(rx_params, phy)) {
      return;
    }
  }

  // Construct the TX stream.
  const radio_iio_tx_stream::stream_description  tx_desc{.device_name  = get_iio_tx_streamer_name(phy.get_rfic_type()),
                                                         .nof_tx_ports = config.tx_port_config.size(),
                                                         .tx_buffer_size = get_iio_default_buffer_size(config.srate_Hz),
                                                         .enable_metrics = config.enable_metrics,
                                                         .enable_block_alignment = config.enable_tx_block_alignment};
  const radio_iio_tx_stream::stream_dependencies tx_deps{.context            = dependencies.context,
                                                         .fpga_status_reader = phy.get_fpga_status_reader(),
                                                         .notifier           = dependencies.notifier,
                                                         .logger             = dependencies.logger,
                                                         .timeline           = timeline};
  tx_stream = create_iio_tx_stream(tx_desc, tx_deps);
  if (tx_stream == nullptr) {
    logger.error("[IIO] TX stream construction failed.");
    return;
  }

  // Construct the RX stream.
  const radio_iio_rx_stream::stream_description  rx_desc{.device_name  = get_iio_rx_streamer_name(phy.get_rfic_type()),
                                                         .nof_rx_ports = config.rx_port_config.size(),
                                                         .rx_buffer_size = get_iio_default_buffer_size(config.srate_Hz),
                                                         .enable_metrics = config.enable_metrics,
                                                         .enable_block_alignment = config.enable_rx_block_alignment};
  const radio_iio_rx_stream::stream_dependencies rx_deps{.context            = dependencies.context,
                                                         .fpga_status_reader = phy.get_fpga_status_reader(),
                                                         .notifier           = dependencies.notifier,
                                                         .logger             = dependencies.logger,
                                                         .timeline           = timeline};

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
  auto expected = device_states::SUCCESSFUL_INIT;
  if (!state.compare_exchange_strong(expected, device_states::STOP)) {
    return;
  }

  // Each call blocks until the respective streaming device is fully stopped.
  tx_stream->stop();
  rx_stream->stop();
}

bool radio_iio_device::tune_tx_phy_channel(const tx_port_params& tx_params, radio_iio_phy_device& phy) const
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

bool radio_iio_device::tune_rx_phy_channel(const rx_port_params& rx_params, radio_iio_phy_device& phy) const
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
