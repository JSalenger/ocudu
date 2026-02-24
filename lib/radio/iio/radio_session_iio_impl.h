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

#include "radio_iio_device.h"
#include "ocudu/ocudulog/ocudulog.h"
#include "ocudu/radio/radio_management_plane.h"
#include "ocudu/radio/radio_session.h"

namespace ocudu {

/// Radio session based on IIO that implements the management and data plane
/// functions.
class radio_session_iio_impl : public radio_session, private radio_management_plane
{
private:
  /// Enumerates possible IIO session states.
  enum class states { UNINITIALIZED = 0, SUCCESSFUL_INIT, STOP };
  /// Maps ports to stream and channel indexes.
  using port_to_stream_channel = std::pair<unsigned, unsigned>;
  /// Indicates the current state.
  std::atomic<states> state = {states::UNINITIALIZED};
  /// Indexes the transmitter port indexes into stream and channel index as
  /// first and second.
  static_vector<port_to_stream_channel, RADIO_MAX_NOF_PORTS> tx_port_map;
  /// Indexes the receiver port indexes into stream and channel index as first
  /// and second.
  static_vector<port_to_stream_channel, RADIO_MAX_NOF_PORTS> rx_port_map;
  /// IIO devices.
  std::vector<std::unique_ptr<radio_iio_device>> devices;
  /// IIO context.
  ::iio_context* context = NULL;
  /// IIO device type.
  std::string dev_type = "";
  /// IIO backend device. Single local USB device is assumed by default.
  std::string dev_backend = "usb:";

  /// Indicates if the reception streams require start.
  bool stream_start_required = true;
  /// Asynchronous executor.
  task_executor& async_executor;

  /// Event notifier.
  radio_event_notifier& notifier;
  /// RF logger.
  ocudulog::basic_logger& logger;

  /// \brief Sets transmission gain of an RF port.
  /// \param[in] port_idx Port index.
  /// \param[in] gain_dB Gain value in dB.
  /// \return True if the port index and gain value are valid, and no exception
  /// is caught. Otherwise false.
  bool set_tx_gain_iio(unsigned port_idx, double gain_dB);

  /// \brief Set reception gain of an RF port.
  /// \param[in] port_idx Port index.
  /// \param[in] gain_dB Gain value in dB.
  /// \return True if the port index and gain value are valid, and no exception
  /// is caught. Otherwise false.
  bool set_rx_gain_iio(unsigned port_idx, double gain_dB);

  /// \brief Set the transmission center frequency of all ports related to a
  /// stream. \param[in] stream_id      Radio stream identifier. \param[in]
  /// center_freq_Hz New center frequency in Hertz. \return True if the
  /// operation is successful. Otherwise, false.
  bool set_tx_freq_iio(unsigned stream_id, double center_freq_Hz);

  /// \brief Set the reception center frequency of all ports related to a
  /// stream. \param[in] stream_id      Radio stream identifier. \param[in]
  /// center_freq_Hz New center frequency in Hertz. \return True if the
  /// operation is successful. Otherwise, false.
  bool set_rx_freq_iio(unsigned stream_id, double center_freq_Hz);

public:
  /// Returns the current RF timestamp.
  baseband_gateway_timestamp read_current_time() override;

  /// Constructs a radio session based on IIO.
  ///
  /// \param[in] radio_config    Provides the required parameters to start an
  /// IIO radio based session. \param[in] async_executor_ Provides a task
  /// executor to perform asynchronous tasks. \param[in] notifier_ Provides a
  /// radio event notification handler. \note Use is_successful() to check that
  /// the instance was successfully initialized.
  radio_session_iio_impl(const radio_configuration::radio& radio_config,
                         task_executor&                    async_executor_,
                         radio_event_notifier&             notifier_);

  /// Destructor.
  ~radio_session_iio_impl()
  {
    // Clean up the IIO context.
    iio_context_cleanup(context, logger);
  }

  /// \brief Indicates if the radio session was initialized successfully.
  /// \return True if no exception is caught during initialization. Otherwise
  /// false.
  bool is_successful() const { return (state.load() != states::UNINITIALIZED); }

  // See interface for documentation.
  radio_management_plane& get_management_plane() override { return *this; }

  // See interface for documentation.
  baseband_gateway& get_baseband_gateway(unsigned stream_id) override
  {
    ocudu_assert(stream_id < devices.size(),
                 "Stream identifier (i.e., {}) exceeds the number of baseband "
                 "gateways (i.e., {})",
                 stream_id,
                 devices.size());
    return *devices[stream_id];
  }

  // See interface for documentation.
  void start(baseband_gateway_timestamp init_time) override;

  // See interface for documentation.
  void stop() override;

  // See interface for documentation.
  bool set_tx_gain(unsigned port_idx, double gain_dB) override { return set_tx_gain_iio(port_idx, gain_dB); }

  // See interface for documentation.
  bool set_rx_gain(unsigned port_idx, double gain_dB) override { return set_rx_gain_iio(port_idx, gain_dB); }

  // See interface for documentation.
  bool set_tx_freq(unsigned stream_id, double center_freq_Hz) override
  {
    return set_tx_freq_iio(stream_id, center_freq_Hz);
  }

  // See interface for documentation.
  bool set_rx_freq(unsigned stream_id, double center_freq_Hz) override
  {
    return set_rx_freq_iio(stream_id, center_freq_Hz);
  }
};
} // namespace ocudu
