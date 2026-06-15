// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "radio_iio_tx_stream.h"
#include <atomic>
#include <vector>

namespace ocudu {

/// TX stream implementation for the libiio v1.x API.
class radio_iio_tx_stream_v1_impl : public radio_iio_tx_stream
{
public:
  /// \brief Constructs a v1-API IIO transmit stream.
  /// \param[in] description Stream configuration parameters.
  /// \param[in] notifier_   Radio notifier.
  /// \param[in] logger_     OCUDU logger.
  radio_iio_tx_stream_v1_impl(const stream_description& description,
                              radio_event_notifier&     notifier_,
                              ocudulog::basic_logger&   logger_);

  ~radio_iio_tx_stream_v1_impl() override;

  // See radio_iio_tx_stream / baseband_gateway_transmitter for documentation.
  void     transmit(const baseband_gateway_buffer_reader&        data,
                    const baseband_gateway_transmitter_metadata& metadata) override;
  unsigned get_buffer_size() const override;
  void     stop() override;
  void     wait_stop() override;
  bool     init_successful() override;

private:
  /// Transmit stream states.
  enum class tx_states : unsigned { UNINITIALIZED = 0, SUCCESSFUL_INIT, STREAMING, STOP };

  /// Pointer to an IIO Tx streaming device, owned by the IIO context.
  ::iio_device* tx_device = nullptr;
  /// Vector of pointers to IIO (I) Tx channels.
  std::vector<::iio_channel*> tx_i;
  /// Vector of pointers to IIO (Q) Tx channels.
  std::vector<::iio_channel*> tx_q;
  /// IIO channel mask.
  ::iio_channels_mask* tx_mask = nullptr;
  /// IIO buffer.
  ::iio_buffer* tx_buffer = nullptr;
  /// IIO Tx stream wrapping the buffer.
  ::iio_stream* tx_stream = nullptr;
  /// Tx sample size in bytes.
  size_t tx_sample_size = 0;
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
  /// Transmission state.
  std::atomic<tx_states> state{tx_states::UNINITIALIZED};
  /// Radio notification interface.
  radio_event_notifier& notifier;
  /// RF logger.
  ocudulog::basic_logger& logger;
};

} // namespace ocudu
