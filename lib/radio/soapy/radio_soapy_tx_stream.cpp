// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_soapy_tx_stream.h"
#include "radio_soapy_time.h"
#include "ocudu/adt/static_vector.h"
#include "ocudu/radio/radio_constants.h"
#include <SoapySDR/Errors.h>
#include <SoapySDR/Formats.h>

using namespace ocudu;

/// Status polling timeout in microseconds.
static constexpr long STATUS_TIMEOUT_US = 1000;
/// Transmit timeout in microseconds.
static constexpr long TRANSMIT_TIMEOUT_US = 100000;
/// Upper limit of the number of samples per write.
static constexpr unsigned MAX_BUFFER_SIZE = 4096;

radio_soapy_tx_stream::radio_soapy_tx_stream(SoapySDR::Device&         device_,
                                             const stream_description& description,
                                             task_executor&            async_executor_,
                                             radio_event_notifier&     notifier_) :
  device(device_),
  async_executor(async_executor_),
  notifier(notifier_),
  id(description.id),
  srate_Hz(description.srate_Hz),
  has_hardware_time(description.has_hardware_time),
  nof_channels(description.channels.size())
{
  try {
    stream = device.setupStream(SOAPY_SDR_TX, SOAPY_SDR_CS16, description.channels, description.args);
    // The MTU is a hint. A driver can report a very large one.
    buffer_size = std::max<size_t>(1, std::min<size_t>(device.getStreamMTU(stream), MAX_BUFFER_SIZE));
  } catch (const std::exception& e) {
    fmt::println(stderr, "Error: failed to set up transmit stream {}. {}.", id, e.what());
    stream = nullptr;
  }
}

radio_soapy_tx_stream::~radio_soapy_tx_stream()
{
  if (stream != nullptr) {
    try {
      device.closeStream(stream);
    } catch (const std::exception& e) {
      fmt::println(stderr, "Error: failed to close transmit stream {}. {}.", id, e.what());
    }
  }
}

bool radio_soapy_tx_stream::start()
{
  if (stream == nullptr) {
    return false;
  }

  stop_control.reset();
  is_transmitting = false;

  try {
    int ret = device.activateStream(stream, 0, 0);
    if (ret != 0) {
      fmt::println("Error: failed to start transmit stream {}. {}.", id, SoapySDR_errToStr(ret));
      return false;
    }
  } catch (const std::exception& e) {
    fmt::println("Error: failed to start transmit stream {}. {}.", id, e.what());
    return false;
  }

  report_error_if_not(async_executor.defer([this, token = stop_control.get_token()]() { run_recv_status(); }),
                      "Unable to run the SoapySDR transmit status task");
  return true;
}

void radio_soapy_tx_stream::recv_status()
{
  size_t    chan_mask = 0;
  int       flags     = 0;
  long long time_ns   = 0;
  int       ret       = 0;
  try {
    ret = device.readStreamStatus(stream, chan_mask, flags, time_ns, STATUS_TIMEOUT_US);
  } catch (const std::exception& e) {
    fmt::println(stderr, "Error: reading the status of transmit stream {}. {}.", id, e.what());
    status_supported = false;
    return;
  }

  radio_event_notifier::event_description event = {.stream_id  = id,
                                                   .channel_id = std::nullopt,
                                                   .source     = radio_event_source::TRANSMIT,
                                                   .type       = radio_event_type::UNDEFINED,
                                                   .timestamp  = std::nullopt};
  switch (ret) {
    case SOAPY_SDR_TIMEOUT:
    case 0:
      return;
    case SOAPY_SDR_NOT_SUPPORTED:
      // The driver does not report the status of the stream. Stop polling.
      status_supported = false;
      return;
    case SOAPY_SDR_UNDERFLOW:
      event.type = radio_event_type::UNDERFLOW;
      break;
    case SOAPY_SDR_TIME_ERROR:
      event.type = radio_event_type::LATE;
      break;
    default:
      event.type = radio_event_type::OTHER;
      break;
  }

  // A late or underflowed transmission loses the continuity of the stream.
  if (event.type == radio_event_type::UNDERFLOW || event.type == radio_event_type::LATE) {
    is_transmitting = false;
  }

  notifier.on_radio_rt_event(event);
}

void radio_soapy_tx_stream::run_recv_status()
{
  auto token = stop_control.get_token();
  if (OCUDU_UNLIKELY(token.is_stop_requested()) || !status_supported) {
    return;
  }

  recv_status();

  report_error_if_not(async_executor.defer([this, tk = std::move(token)]() { run_recv_status(); }),
                      "Unable to run the SoapySDR transmit status task");
}

void radio_soapy_tx_stream::transmit(const baseband_gateway_buffer_reader&        data,
                                     const baseband_gateway_transmitter_metadata& tx_md)
{
  auto token = stop_control.get_token();
  if (OCUDU_UNLIKELY(token.is_stop_requested())) {
    return;
  }

  report_fatal_error_if_not(data.get_nof_channels() == nof_channels, "Number of channels does not match.");

  // Nothing to send in this block. The next transmission must start with a timestamp.
  if (tx_md.is_empty) {
    if (is_transmitting) {
      notifier.on_radio_rt_event({.stream_id  = id,
                                  .channel_id = 0,
                                  .source     = radio_event_source::TRANSMIT,
                                  .type       = radio_event_type::END_OF_BURST,
                                  .timestamp  = tx_md.ts});
    }
    is_transmitting = false;
    return;
  }

  // Range of the buffer with the actual transmission.
  const unsigned data_start  = tx_md.tx_start.value_or(0);
  const unsigned data_end    = tx_md.tx_end.value_or(data.get_nof_samples());
  const unsigned nof_samples = data_end > data_start ? data_end - data_start : 0;
  if (nof_samples == 0) {
    return;
  }

  const baseband_gateway_timestamp start_ts = tx_md.ts + data_start;

  // A new burst starts when the transmission is not contiguous with the previous one.
  const bool is_new_burst = !is_transmitting || start_ts != next_tx_ts;
  if (is_new_burst) {
    notifier.on_radio_rt_event({.stream_id  = id,
                                .channel_id = 0,
                                .source     = radio_event_source::TRANSMIT,
                                .type       = radio_event_type::START_OF_BURST,
                                .timestamp  = start_ts});
  }

  unsigned nof_txd_samples = 0;
  bool     set_time        = is_new_burst && has_hardware_time;
  unsigned nof_timeouts    = 0;
  while (nof_txd_samples < nof_samples) {
    if (OCUDU_UNLIKELY(token.is_stop_requested())) {
      return;
    }

    static_vector<const void*, RADIO_MAX_NOF_CHANNELS> ptrs;
    for (unsigned ch = 0; ch != nof_channels; ++ch) {
      ptrs.push_back(data[ch].data() + data_start + nof_txd_samples);
    }

    int       flags   = set_time ? SOAPY_SDR_HAS_TIME : 0;
    long long time_ns = set_time ? soapy_samples_to_ns(start_ts + nof_txd_samples, srate_Hz) : 0;
    int       n       = 0;
    try {
      n = device.writeStream(stream, ptrs.data(), nof_samples - nof_txd_samples, flags, time_ns, TRANSMIT_TIMEOUT_US);
    } catch (const std::exception& e) {
      fmt::println(stderr, "Error: failed transmitting samples. {}.", e.what());
      is_transmitting = false;
      return;
    }

    if (n > 0) {
      nof_txd_samples += n;
      // Only the first write of a burst carries a timestamp.
      set_time     = false;
      nof_timeouts = 0;
      continue;
    }

    radio_event_notifier::event_description event = {.stream_id  = id,
                                                     .channel_id = std::nullopt,
                                                     .source     = radio_event_source::TRANSMIT,
                                                     .type       = radio_event_type::UNDEFINED,
                                                     .timestamp  = start_ts};
    switch (n) {
      case SOAPY_SDR_TIMEOUT:
        // Give up on a stuck device instead of blocking the transmit thread forever.
        if (++nof_timeouts >= 10) {
          fmt::println(stderr, "Error: exceeded maximum number of timed out transmit calls.");
          is_transmitting = false;
          return;
        }
        continue;
      case SOAPY_SDR_UNDERFLOW:
        event.type = radio_event_type::UNDERFLOW;
        break;
      case SOAPY_SDR_TIME_ERROR:
        event.type = radio_event_type::LATE;
        break;
      default:
        event.type = radio_event_type::OTHER;
        break;
    }
    notifier.on_radio_rt_event(event);
    is_transmitting = false;
    return;
  }

  next_tx_ts      = start_ts + nof_txd_samples;
  is_transmitting = true;
}

void radio_soapy_tx_stream::stop()
{
  // Once the stop is complete, no more asynchronous calls and transmissions will take place.
  stop_control.stop();

  if (stream == nullptr) {
    return;
  }

  try {
    device.deactivateStream(stream, 0, 0);
  } catch (const std::exception& e) {
    fmt::println("Error: failed to stop transmit stream {}. {}.", id, e.what());
  }

  if (is_transmitting) {
    is_transmitting = false;
    notifier.on_radio_rt_event({.stream_id  = id,
                                .channel_id = 0,
                                .source     = radio_event_source::TRANSMIT,
                                .type       = radio_event_type::END_OF_BURST,
                                .timestamp  = std::nullopt});
  }
}
