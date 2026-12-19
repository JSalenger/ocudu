// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/gateways/baseband/baseband_gateway_timestamp.h"
#include "ocudu/gateways/baseband/baseband_gateway_transmitter.h"
#include "ocudu/gateways/baseband/buffer/baseband_gateway_buffer_reader.h"
#include "ocudu/radio/radio_event_notifier.h"
#include "ocudu/support/executors/task_executor.h"
#include "ocudu/support/synchronization/stop_event.h"
#include <SoapySDR/Device.hpp>
#include <atomic>
#include <vector>

namespace ocudu {

/// Transmit stream of the experimental SoapySDR radio.
class radio_soapy_tx_stream : public baseband_gateway_transmitter
{
public:
  struct stream_description {
    unsigned            id;
    double              srate_Hz;
    std::vector<size_t> channels;
    SoapySDR::Kwargs    args;
    /// Whether the device provides hardware timestamps. Otherwise, the samples are sent as soon as possible.
    bool has_hardware_time;
  };

  radio_soapy_tx_stream(SoapySDR::Device&         device_,
                        const stream_description& description,
                        task_executor&            async_executor_,
                        radio_event_notifier&     notifier_);

  ~radio_soapy_tx_stream() override;

  /// Indicates the stream was successfully set up.
  bool is_successful() const { return stream != nullptr; }

  /// Maximum number of samples per write.
  unsigned get_buffer_size() const { return buffer_size; }

  /// Starts streaming and the asynchronous status polling. Returns false on error.
  bool start();

  /// Stops streaming.
  void stop();

  // See interface for documentation.
  void transmit(const baseband_gateway_buffer_reader&        data,
                const baseband_gateway_transmitter_metadata& metadata) override;

private:
  /// Polls the stream status once and notifies the events.
  void recv_status();

  /// Polls the stream status and enqueues itself again.
  void run_recv_status();

  SoapySDR::Device&     device;
  task_executor&        async_executor;
  radio_event_notifier& notifier;
  unsigned              id;
  double                srate_Hz;
  bool                  has_hardware_time;
  unsigned              nof_channels;
  unsigned              buffer_size = 0;
  SoapySDR::Stream*     stream      = nullptr;
  /// Timestamp that continues the last transmission.
  baseband_gateway_timestamp next_tx_ts = 0;
  /// Whether a transmission is going on, which a gap in the timestamps ends.
  std::atomic<bool> is_transmitting{false};
  /// Whether the device supports reading the stream status.
  std::atomic<bool>    status_supported{true};
  rt_stop_event_source stop_control;
};

} // namespace ocudu
