// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include <iio.h>
#include "ocudu/gateways/baseband/baseband_gateway_receiver.h"
#include "ocudu/gateways/baseband/buffer/baseband_gateway_buffer_writer.h"
#include "ocudu/ocudulog/ocudulog.h"
#include "ocudu/radio/radio_event_notifier.h"
#include <string>

namespace ocudu {

class radio_iio_phy_device;

/// \brief Abstract base for an IIO-backed gateway receiver.
///
/// Two implementations exist - one for the libiio v0.x (legacy) API and one for the v1.x API.
/// The build system selects one of them depending on the detected libiio version.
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
    /// Port identifier (e.g. "A_BALANCED", "B_BALANCED").
    std::string rf_port_id;
    /// IIO device type label.
    std::string iio_stream_type;
    /// IIO context that owns the streaming device.
    ::iio_context* context;
    /// PHY device wrapper used for tuning gain / LO / bandwidth / port selection.
    radio_iio_phy_device* phy_device;
  };

  virtual ~radio_iio_rx_stream() = default;

  /// Gets the optimal receiver buffer size in samples.
  virtual unsigned get_buffer_size() const = 0;

  /// \brief Starts the receive stream at the time indicated by \c init_time.
  ///
  /// \param[in] init_time IIO system timestamp value at which the receive
  /// stream should start.
  virtual void start(baseband_gateway_timestamp init_time) = 0;

  /// Stops the reception.
  virtual void stop() = 0;

  /// Waits until the receive stream has stopped.
  virtual void wait_stop() = 0;

  /// Returns true when the stream initialised successfully.
  virtual bool init_successful() = 0;
};

} // namespace ocudu
