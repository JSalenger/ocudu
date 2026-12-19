// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/gateways/baseband/baseband_gateway_receiver.h"
#include "ocudu/gateways/baseband/baseband_gateway_timestamp.h"
#include "ocudu/radio/radio_event_notifier.h"
#include "ocudu/support/synchronization/stop_event.h"
#include <SoapySDR/Device.hpp>
#include <vector>

namespace ocudu {

/// Receive stream of the experimental SoapySDR radio.
class radio_soapy_rx_stream : public baseband_gateway_receiver
{
public:
  struct stream_description {
    unsigned            id;
    double              srate_Hz;
    std::vector<size_t> channels;
    SoapySDR::Kwargs    args;
    /// Whether the device provides hardware timestamps. Otherwise, the stream counts samples.
    bool has_hardware_time;
  };

  radio_soapy_rx_stream(SoapySDR::Device&         device_,
                        const stream_description& description,
                        radio_event_notifier&     notifier_);

  ~radio_soapy_rx_stream() override;

  /// Indicates the stream was successfully set up.
  bool is_successful() const { return stream != nullptr; }

  /// Maximum number of samples per read.
  unsigned get_buffer_size() const { return buffer_size; }

  /// Timestamp of the sample that follows the last received one.
  baseband_gateway_timestamp get_next_timestamp() const { return next_ts; }

  /// Starts streaming at the given time. Returns false on error.
  bool start(baseband_gateway_timestamp init_time);

  /// Stops streaming. Returns false on error.
  bool stop();

  // See interface for documentation.
  metadata receive(baseband_gateway_buffer_writer& data) override;

private:
  SoapySDR::Device&          device;
  radio_event_notifier&      notifier;
  unsigned                   id;
  double                     srate_Hz;
  bool                       has_hardware_time;
  unsigned                   nof_channels;
  unsigned                   buffer_size = 0;
  SoapySDR::Stream*          stream      = nullptr;
  baseband_gateway_timestamp next_ts     = 0;
  rt_stop_event_source       stop_control;
};

} // namespace ocudu
