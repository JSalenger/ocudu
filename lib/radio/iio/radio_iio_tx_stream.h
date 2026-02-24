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
#include "ocudu/gateways/baseband/baseband_gateway_transmitter.h"
#include "ocudu/gateways/baseband/buffer/baseband_gateway_buffer_reader.h"
#include "ocudu/radio/radio_configuration.h"
#include "ocudu/radio/radio_event_notifier.h"
#include "ocudu/support/executors/task_executor.h"
#ifdef IIO_LEGACY
#include <iio.h>
#else
#include <iio/iio.h>
#endif

namespace ocudu {

/// Implements a gateway transmitter based on an IIO transmit stream.
class radio_iio_tx_stream : public baseband_gateway_transmitter
{
public:
  /// Describes the necessary parameters to create an IIO transmit stream.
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

  /// \brief Constructs an IIO transmit stream.
  ///
  /// \param[in] description Stream configuration parameters.
  /// \param[in] notifier_   Radio notifier.
  /// \param[in] logger_     OCUDU logger.
  radio_iio_tx_stream(const stream_description& description,
                      radio_event_notifier&     notifier_,
                      ocudulog::basic_logger&   logger_);

  /// Destructor.
  ~radio_iio_tx_stream()
  {
    // Clean up the Tx stream.
#ifdef IIO_LEGACY
    iio_tx_stream_cleanup(tx_stream, tx_i, iio_stream_type, logger);
#else
    iio_tx_stream_cleanup(tx_stream, tx_buffer, tx_mask, iio_stream_type, logger);
#endif
  }

  // See interface for documentation.
  void transmit(const baseband_gateway_buffer_reader&        data,
                const baseband_gateway_transmitter_metadata& metadata) override;

  /// Gets the optimal transmitter buffer size.
  unsigned get_buffer_size() const;

  /// Stop the transmission.
  void stop();

  /// Wait until radio is notify_stop.
  void wait_stop();

  /// Checks if the stream is successfully initialized.
  bool init_successful();

private:
  /// Transmit stream states.
  // *** TBD: Revise meaningful states for libiio?
  enum class tx_states : unsigned { UNINITIALIZED = 0, SUCCESSFUL_INIT, CONTINUOUS_TX, BURST_TX, WAIT, STOP };

  /// Pointer to an IIO Tx streaming device.
  ::iio_device* tx_device = nullptr;
  /// Vector of pointers to IIO (I) Tx channels.
  std::vector<::iio_channel*> tx_i;
  /// Vector of pointers to IIO (Q) Tx channels.
  std::vector<::iio_channel*> tx_q;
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
  /// IIO buffer (Tx streamer).
  ::iio_buffer* tx_stream = nullptr;
#else
  /// IIO channel mask.
  ::iio_channels_mask* tx_mask = nullptr;
  /// IIO buffer.
  ::iio_buffer* tx_buffer = nullptr;
  /// IIO Tx stream.
  ::iio_stream* tx_stream = nullptr;
#endif
  // Tx sample size.
  size_t tx_sample_size;
  /// Transmission state.
  std::atomic<tx_states> state = {tx_states::UNINITIALIZED};
  /// Radio notification interface.
  radio_event_notifier& notifier;
  /// RF logger.
  ocudulog::basic_logger& logger;
};

} // namespace ocudu
