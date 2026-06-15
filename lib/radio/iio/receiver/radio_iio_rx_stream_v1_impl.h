// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "radio_iio_rx_stream.h"
#include <atomic>
#include <vector>

namespace ocudu {

/// RX stream implementation for the libiio v1.x API.
class radio_iio_rx_stream_v1_impl : public radio_iio_rx_stream
{
public:
  /// \brief Constructs a v1-API IIO receive stream.
  /// \param[in] description Stream configuration parameters.
  /// \param[in] notifier_   Radio notifier.
  /// \param[in] logger_     OCUDU logger.
  radio_iio_rx_stream_v1_impl(const stream_description& description,
                         radio_event_notifier&     notifier_,
                         ocudulog::basic_logger&   logger_);

  ~radio_iio_rx_stream_v1_impl() override;

  // See radio_iio_rx_stream / baseband_gateway_receiver for documentation.
  metadata receive(baseband_gateway_buffer_writer& data) override;
  unsigned get_buffer_size() const override;
  void     start(baseband_gateway_timestamp init_time) override;
  void     stop() override;
  void     wait_stop() override;
  bool     init_successful() override;

private:
  /// Receive stream states.
  enum class rx_states : unsigned { UNINITIALIZED = 0, SUCCESSFUL_INIT, STREAMING, STOP };

  /// Pointer to an IIO Rx streaming device, owned by the IIO context.
  ::iio_device* rx_device = nullptr;
  /// Vector of pointers to IIO (I) Rx channels.
  std::vector<::iio_channel*> rx_i;
  /// Vector of pointers to IIO (Q) Rx channels.
  std::vector<::iio_channel*> rx_q;
  /// IIO channel mask.
  ::iio_channels_mask* rx_mask = nullptr;
  /// IIO buffer.
  ::iio_buffer* rx_buffer = nullptr;
  /// IIO Rx stream wrapping the buffer.
  ::iio_stream* rx_stream = nullptr;
  /// Rx sample size in bytes.
  size_t rx_sample_size = 0;
  /// Analog bandwidth in Hz.
  double bw_Hz;
  /// Baseband sampling rate in Hz.
  double srate_Hz;
  /// LO frequency in Hz.
  double lo_freq_Hz;
  /// Port identifier.
  std::string rf_port_id;
  /// IIO stream type label.
  std::string iio_stream_type;
  /// IIO context.
  ::iio_context* context = nullptr;
  /// PHY device wrapper used to tune the AD936x.
  radio_iio_phy_device* phy_device = nullptr;
  /// Reception state.
  std::atomic<rx_states> state{rx_states::UNINITIALIZED};
  /// Radio notification interface.
  radio_event_notifier& notifier;
  /// RF logger.
  ocudulog::basic_logger& logger;
};

} // namespace ocudu
