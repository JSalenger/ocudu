/*
 *
 * Copyright 2021-2025 Software Radio Systems Limited
 *
 * By using this file, you agree to the terms and conditions set
 * forth in the LICENSE file which can be found at the top level of
 * the distribution.
 *
 */

#pragma once

#include "radio_iio_rx_stream.h"
#include "radio_iio_tx_stream.h"
#include "ocudu/gateways/baseband/baseband_gateway.h"

namespace ocudu {

/// Maximum number of supported streams (per direction).
constexpr unsigned MAX_NOF_STREAMS = 2;
/// Maximum number of channels supported per stream.
constexpr unsigned MAX_NOF_CHANNELS_PER_STREAM = 2;

/// \brief IIO device management class.
///
/// It implements the baseband gateway interface for IIO radios.
class radio_iio_device : public baseband_gateway
{
public:
  /// Parameters specific to each transmit port.
  struct tx_port_params {
    /// TX gain.
    double tx_gain_dB;
    /// TX frequency in Hz.
    double tx_freq_Hz;
  };

  /// Parameters specific to each receive port.
  struct rx_port_params {
    /// RX gain.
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
    /// IIO dev type.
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
                   ocudulog::basic_logger& logger_);

  // See interface for documentation.
  baseband_gateway_transmitter& get_transmitter() override { return *tx_stream; }

  // See interface for documentation.
  baseband_gateway_receiver& get_receiver() override { return *rx_stream; }

  // See interface for documentation.
  unsigned get_transmitter_optimal_buffer_size() const override { return tx_stream->get_buffer_size(); }

  // See interface for documentation.
  unsigned get_receiver_optimal_buffer_size() const override { return rx_stream->get_buffer_size(); }

  /// Gets the transmit port instance.
  radio_iio_tx_stream& get_tx_stream() { return *tx_stream; }

  /// Gets the receive port instance.
  radio_iio_rx_stream& get_rx_stream() { return *rx_stream; }

  /// Sets the transmit gain for a specific port.
  bool set_tx_gain(unsigned i_channel, double gain_dB);

  /// Sets the receive gain for a specific port.
  bool set_rx_gain(unsigned i_channel, double gain_dB);

  /// Checks if the card and its radio streams are successfully initialized.
  bool is_successful() const
  {
    return tx_stream && tx_stream->init_successful() && rx_stream && rx_stream->init_successful() &&
           (state.load() == device_states::SUCCESSFUL_INIT);
  }

  /// Stops the radio streams and disables the IIO device.
  void stop();

private:
  /// States of the IIO card.
  enum class device_states { UNINITIALIZED = 0, SUCCESSFUL_INIT, STOP };

  /// Current decive state.
  std::atomic<device_states> state = {device_states::UNINITIALIZED};
  /// Transmit stream.
  std::unique_ptr<radio_iio_tx_stream> tx_stream;
  /// Receive stream.
  std::unique_ptr<radio_iio_rx_stream> rx_stream;

  /// Device identifier.
  unsigned dev_id;
  /// Number of RF ports in the Tx stream.
  unsigned nof_tx_ports;
  /// Number of RF ports in the Rx stream.
  unsigned nof_rx_ports;
  /// IIO device configuration parameters.
  iio_dev_config config;
  /// Logger instance.
  ocudulog::basic_logger& logger;
  /// Receive timeout in microseconds.
  static constexpr double rx_timeout_us = 1000;
};

} // namespace ocudu
