// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "receiver/radio_iio_rx_stream.h"
#include "transmitter/radio_iio_tx_stream.h"
#include "ocudu/gateways/baseband/baseband_gateway.h"
#include "ocudu/ocudulog/ocudulog.h"
#include "ocudu/support/executors/task_executor.h"
#include <atomic>
#include <memory>
#include <vector>

namespace ocudu {

class radio_iio_phy_device;

/// Maximum number of supported streams (per direction).
constexpr unsigned MAX_NOF_STREAMS = 2;
/// Maximum number of channels supported per stream.
constexpr unsigned MAX_NOF_CHANNELS_PER_STREAM = 2;

/// \brief Implements baseband gateway interface for IIO-supported radios.
///
/// Each instance owns one TX stream and one RX stream. Tuning of the underlying AD936x PHY is delegated to a shared
/// \c radio_iio_phy_device owned by the session.
class radio_iio_device : public baseband_gateway
{
public:
  /// Parameters specific to each transmit port.
  struct tx_port_params {
    /// TX gain in dB.
    double tx_gain_dB;
    /// TX frequency in Hz.
    double tx_freq_Hz;
  };

  /// Parameters specific to each receive port.
  struct rx_port_params {
    /// RX gain in dB.
    double rx_gain_dB;
    /// RX frequency in Hz.
    double rx_freq_Hz;
  };

  /// IIO device configuration parameters.
  struct iio_dev_config {
    /// Device identifier.
    unsigned device_id;
    /// Analog bandwidth in Hz.
    double bw_Hz;
    /// Baseband sampling rate in Hz.
    double srate_Hz;
    /// IIO dev type label.
    std::string iio_dev_type;
    /// IIO context.
    ::iio_context* context;
    /// Number of Tx RF ports.
    unsigned nof_tx_ports;
    /// Number of Rx RF ports.
    unsigned nof_rx_ports;
    /// TX port configuration parameters.
    std::vector<tx_port_params> tx_port_config;
    /// RX port configuration parameters.
    std::vector<rx_port_params> rx_port_config;
  };

  /// Constructs an IIO radio device.
  radio_iio_device(task_executor&          async_executor,
                   radio_event_notifier&   notifier,
                   const iio_dev_config&   config_,
                   radio_iio_phy_device&   phy_device_,
                   ocudulog::basic_logger& logger_);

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
  bool is_successful() const;

  /// Stops the radio streams.
  void stop();

private:
  /// States of the IIO device.
  enum class device_states { UNINITIALIZED = 0, SUCCESSFUL_INIT, STOP };

  /// Current device state.
  std::atomic<device_states> state{device_states::UNINITIALIZED};
  /// Transmit stream.
  std::unique_ptr<radio_iio_tx_stream> tx_stream;
  /// Receive stream.
  std::unique_ptr<radio_iio_rx_stream> rx_stream;
  /// IIO device configuration parameters.
  iio_dev_config config;
  /// Logger instance.
  ocudulog::basic_logger& logger;
};

} // namespace ocudu
