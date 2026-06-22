// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/gateways/baseband/baseband_gateway_receiver.h"
#include "ocudu/ocudulog/ocudulog.h"
#include <atomic>
#include <iio.h>
#include <memory>
#include <vector>

namespace ocudu {

class radio_iio_phy_device;
class radio_event_notifier;

/// \brief Abstract base for an IIO-backed gateway receiver.
///
/// Two implementations exist - one for the libiio v0.x (legacy) API and one for the v1.x API.
/// The build system selects one of them depending on the detected libiio version.
class radio_iio_rx_stream : public baseband_gateway_receiver
{
public:
  /// Describes the necessary parameters to create an IIO receive stream.
  struct stream_description {
    /// Baseband sampling rate in Hz.
    double srate_Hz;
    /// Number of Rx RF ports.
    size_t nof_rx_ports;
    /// Size of the Rx buffer (in samples).
    unsigned rx_buffer_size;
  };

  /// Describes the dependencies of an IIO receive stream.
  struct stream_dependencies {
    /// IIO context that owns the streaming device.
    ::iio_context& context;
    /// PHY device wrapper used for tuning gain / LO / bandwidth / port selection.
    radio_iio_phy_device& phy_device;
    /// Radio notification interface.
    radio_event_notifier& notifier;
    /// Logger.
    ocudulog::basic_logger& logger;
  };

  radio_iio_rx_stream(const stream_description& description, const stream_dependencies& dependencies) :
    context(dependencies.context),
    phy_device(dependencies.phy_device),
    notifier(dependencies.notifier),
    logger(dependencies.logger),
    srate_Hz(description.srate_Hz),
    nof_rx_ports(description.nof_rx_ports),
    rx_buffer_size(description.rx_buffer_size)
  {
  }

  ~radio_iio_rx_stream() override = default;

  /// Gets the optimal receiver buffer size in samples.
  virtual unsigned get_buffer_size() const = 0;

  /// \brief Starts the receive stream at the time indicated by \c init_time.
  ///
  /// \param[in] init_time IIO system timestamp value at which the receive stream should start.
  virtual void start(baseband_gateway_timestamp init_time) = 0;

  /// Stops the reception.
  virtual void stop() = 0;

  /// Waits until the receive stream has stopped.
  virtual void wait_stop() = 0;

  /// Returns true when the stream initialised successfully.
  bool init_successful() const { return state.load() == rx_states::SUCCESSFUL_INIT; }

protected:
  /// Receive stream states.
  enum class rx_states : unsigned { UNINITIALIZED = 0, SUCCESSFUL_INIT, STREAMING, STOP };

  /// IIO context.
  ::iio_context& context;
  /// PHY device wrapper used to tune the AD936x.
  radio_iio_phy_device& phy_device;
  /// Radio notification interface.
  radio_event_notifier& notifier;
  /// RF logger.
  ocudulog::basic_logger& logger;
  /// Pointer to an IIO Rx streaming device, owned by the IIO context.
  ::iio_device* rx_device = nullptr;
  /// Vector of pointers to IIO (I) Rx channels.
  std::vector<::iio_channel*> rx_i;
  /// Vector of pointers to IIO (Q) Rx channels.
  std::vector<::iio_channel*> rx_q;
  /// IIO buffer.
  ::iio_buffer* rx_buffer = nullptr;

  /// Reception state.
  std::atomic<rx_states> state{rx_states::UNINITIALIZED};

  /// Rx sample size in bytes.
  size_t rx_sample_size = 0;
  /// Analog bandwidth in Hz.
  double bw_Hz;
  /// Baseband sampling rate in Hz.
  double srate_Hz;
  /// Port identifier.
  std::string rf_port_id;
  /// Number of Rx RF ports.
  size_t nof_rx_ports;
  /// Size of the Rx buffer (in samples).
  unsigned rx_buffer_size;
};

/// \brief Builds a concrete IIO receive stream selected at compile time by the legacy/v1 build split.
///
/// \param[in] description  - Stream configuration parameters.
/// \param[in] dependencies - Stream implementation dependencies.
/// \return A valid stream on success, \c nullptr when initialisation failed.
std::unique_ptr<radio_iio_rx_stream> create_iio_rx_stream(const radio_iio_rx_stream::stream_description&  description,
                                                          const radio_iio_rx_stream::stream_dependencies& dependencies);

} // namespace ocudu
