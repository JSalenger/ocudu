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

#include "iio_helper_functions.h"
#include "ocudu/gateways/baseband/baseband_gateway_receiver.h"
#include "ocudu/gateways/baseband/buffer/baseband_gateway_buffer_writer.h"
#include "ocudu/radio/radio_configuration.h"
#include "ocudu/radio/radio_event_notifier.h"
#include "ocudu/support/executors/task_executor.h"
#ifdef IIO_LEGACY
#include <iio.h>
#else
#include <iio/iio.h>
#endif

namespace ocudu {

/// Implements a gateway receiver based on an IIO receive stream.
class radio_iio_rx_stream : public baseband_gateway_receiver
{
public:
  /// Describes the necessary parameters to create an IIO receive stream.
  struct stream_description {
    /// Analog bandwidth in Hz.
    double bw_Hz;
    /// Baseband sampling rate in Hz.
    double srate_Hz;
    /// LO frequency in Hz.
    double lo_freq_Hz;
    /// Port identifier.
    std::string rf_port_id;
    /// IIO stream type.
    std::string iio_stream_type;
    /// IIO context.
    ::iio_context* context;
  };

  /// \brief Constructs an IIO receive stream.
  ///
  /// \param[in] description Stream configuration parameters.
  /// \param[in] notifier_   Radio notifier.
  /// \param[in] logger_     OCUDU logger.
  radio_iio_rx_stream(const stream_description& description,
                      radio_event_notifier&     notifier_,
                      ocudulog::basic_logger&   logger_);

  /// Destructor.
  ~radio_iio_rx_stream()
  {
    // Clean up the Rx stream.
#ifdef IIO_LEGACY
    iio_rx_stream_cleanup(rx_stream, rx_i, iio_stream_type, logger);
#else
    iio_rx_stream_cleanup(rx_stream, rx_buffer, rx_mask, iio_stream_type, logger);
#endif
  }

  // See interface for documentation.
  metadata receive(baseband_gateway_buffer_writer& data) override;

  /// Gets the optimal receiver buffer size.
  unsigned get_buffer_size() const;

  /// \brief Starts the receive stream at the time indicated by \c init_time.
  ///
  /// \param[in] init_time IIO system timestamp value at which the receive
  /// stream should start.
  void start(baseband_gateway_timestamp init_time);

  /// Stop the transmission.
  void stop();

  /// Wait until the receive stream has stopped.
  void wait_stop();

  /// Checks if the stream is successfully initialized.
  bool init_successful();

private:
  /// Receive stream states.
  // *** TBD: REVISE VALID STATES (e.g., remove CONTINUOUS_RX, BURST AND WAIT,
  // AND ADD STREAMING?)
  enum class rx_states : unsigned { UNINITIALIZED = 0, SUCCESSFUL_INIT, CONTINUOUS_RX, BURST_RX, WAIT, STOP };

  /// Pointer to an IIO Rx streaming device.
  ::iio_device* rx_device = nullptr;
  /// Vector of pointers to IIO (I) Tx channels.
  std::vector<::iio_channel*> rx_i;
  /// Vector of pointers to IIO (Q) Tx channels.
  std::vector<::iio_channel*> rx_q;
  /// Analog bandwidth in Hz.
  double bw_Hz;
  /// Baseband sampling rate in Hz.
  double srate_Hz;
  /// LO frequency in Hz.
  double lo_freq_Hz;
  /// Port identifier.
  std::string rf_port_id;
  /// IIO stream type.
  std::string iio_stream_type;
  /// IIO context.
  ::iio_context* context = nullptr;
#ifdef IIO_LEGACY
  /// IIO buffer (Rx streamer).
  ::iio_buffer* rx_stream = nullptr;
#else
  /// IIO channel mask.
  ::iio_channels_mask* rx_mask = nullptr;
  /// IIO buffer.
  ::iio_buffer* rx_buffer = nullptr;
  /// IIO Tx stream.
  ::iio_stream* rx_stream = nullptr;
#endif
  // Rx sample size (in Bytes).
  size_t rx_sample_size;
  /// Reception state.
  std::atomic<rx_states> state = {rx_states::UNINITIALIZED};
  /// Radio notification interface.
  radio_event_notifier& notifier;
  /// RF logger.
  ocudulog::basic_logger& logger;
};

} // namespace ocudu
