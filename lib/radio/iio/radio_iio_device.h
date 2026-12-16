// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "helpers/iio_timeline.h"
#include "receiver/radio_iio_rx_stream.h"
#include "transmitter/radio_iio_tx_stream.h"
#include "ocudu/gateways/baseband/baseband_gateway.h"
#include "ocudu/ocudulog/ocudulog.h"
#include <atomic>
#include <memory>
#include <string>
#include <vector>

namespace ocudu {

class radio_iio_phy_device;

/// \brief Baseband gateway for IIO-supported radios.
///
/// Each instance owns one TX stream and one RX stream. Tuning of the underlying AD936x PHY is delegated to a shared
/// \c radio_iio_phy_device owned by the session.
class radio_iio_device : public baseband_gateway
{
public:
  /// Parameters specific to each transmit port.
  struct tx_port_params {
    /// TX gain in dB.
    double tx_gain_dB = 0;
    /// TX frequency in Hz.
    double tx_freq_Hz = 0;
    /// PHY RF-chain index for tuning, e.g. ad936x-phy "voltage<N>".
    unsigned dev_channel_index = 0;
    /// AD936x RF port routed to this RF chain.
    std::string rf_port;
  };

  /// Parameters specific to each receive port.
  struct rx_port_params {
    /// RX gain in dB.
    double rx_gain_dB = 0;
    /// RX frequency in Hz.
    double rx_freq_Hz = 0;
    /// PHY RF-chain index for tuning, e.g. ad936x-phy "voltage<N>".
    unsigned dev_channel_index = 0;
    /// AD936x RF port routed to this RF chain.
    std::string rf_port;
  };

  /// IIO baseband device configuration parameters.
  struct iio_dev_config {
    /// Analog bandwidth in Hz.
    double bw_Hz = 0;
    /// Baseband sampling rate in Hz.
    double srate_Hz = 0;
    /// TX port configuration parameters.
    std::vector<tx_port_params> tx_port_config;
    /// RX port configuration parameters.
    std::vector<rx_port_params> rx_port_config;
    /// Enables periodic streaming metrics reports.
    bool enable_metrics = false;
    /// Aligns the transmit DMA blocks with the transmit buffers and pushes them as soon as they are full.
    bool enable_tx_block_alignment = true;
    /// Aligns the receive DMA blocks with the lower PHY slot grid by shifting the baseband timeline.
    bool enable_rx_block_alignment = true;
  };

  /// IIO baseband device dependencies.
  struct iio_dev_dependencies {
    /// Radio notification interface.
    radio_event_notifier& notifier;
    /// Logger.
    ocudulog::basic_logger& logger;
    /// IIO context.
    ::iio_context& context;
    /// PHY device wrapper used for tuning gain / LO / bandwidth / port selection.
    radio_iio_phy_device& phy_device;
  };

  /// Constructs an IIO radio device.
  radio_iio_device(const iio_dev_config& config, const iio_dev_dependencies& dependencies);

  // See interface for documentation.
  baseband_gateway_transmitter& get_transmitter() override { return *tx_stream; }

  // See interface for documentation.
  baseband_gateway_receiver& get_receiver() override { return *rx_stream; }

  // See interface for documentation.
  unsigned get_transmitter_optimal_buffer_size() const override { return tx_stream->get_buffer_size(); }

  // See interface for documentation.
  unsigned get_receiver_optimal_buffer_size() const override { return rx_stream->get_buffer_size(); }

  /// Gets the transmit stream instance.
  radio_iio_tx_stream& get_tx_stream() { return *tx_stream; }

  /// Gets the receive stream instance.
  radio_iio_rx_stream& get_rx_stream() { return *rx_stream; }

  /// Checks if the streams are successfully initialized.
  [[nodiscard]] bool is_successful() const;

  /// Stops the radio streams.
  void stop();

private:
  /// Programs the device-wide and the per-channel parameters of the PHY.
  [[nodiscard]] bool configure_phy(radio_iio_phy_device& phy, const iio_dev_config& config) const;

  /// Tunes the TX channel parameters of the PHY.
  [[nodiscard]] bool tune_tx_phy_channel(radio_iio_phy_device& phy, const tx_port_params& tx_params) const;

  /// Tunes the RX channel parameters of the PHY.
  [[nodiscard]] bool tune_rx_phy_channel(radio_iio_phy_device& phy, const rx_port_params& rx_params) const;

  /// States of the IIO device.
  enum class device_states { uninitialized = 0, successful_init, stop };

  /// Current device state.
  std::atomic<device_states> state{device_states::uninitialized};
  /// Logger instance.
  ocudulog::basic_logger& logger;
  /// Baseband timeline shared by the transmit and receive streams. It must outlive them.
  iio_timeline timeline;
  /// Transmit stream.
  std::unique_ptr<radio_iio_tx_stream> tx_stream;
  /// Receive stream.
  std::unique_ptr<radio_iio_rx_stream> rx_stream;
};

} // namespace ocudu
