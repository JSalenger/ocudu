// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_soapy_rx_stream.h"
#include "radio_soapy_time.h"
#include "ocudu/adt/static_vector.h"
#include "ocudu/gateways/baseband/buffer/baseband_gateway_buffer_writer.h"
#include "ocudu/ocuduvec/zero.h"
#include "ocudu/radio/radio_constants.h"
#include <SoapySDR/Errors.h>
#include <SoapySDR/Formats.h>

using namespace ocudu;

/// Receive timeout in microseconds.
static constexpr long RECEIVE_TIMEOUT_US = 200000;
/// Maximum number of consecutive timeouts before giving up.
static constexpr unsigned MAX_NOF_TIMEOUTS = 10;
/// Upper limit of the number of samples per read.
static constexpr unsigned MAX_BUFFER_SIZE = 4096;

radio_soapy_rx_stream::radio_soapy_rx_stream(SoapySDR::Device&         device_,
                                             const stream_description& description,
                                             radio_event_notifier&     notifier_) :
  device(device_),
  notifier(notifier_),
  id(description.id),
  srate_Hz(description.srate_Hz),
  has_hardware_time(description.has_hardware_time),
  nof_channels(description.channels.size())
{
  try {
    stream = device.setupStream(SOAPY_SDR_RX, SOAPY_SDR_CS16, description.channels, description.args);
    // The MTU is a hint. A driver can report a very large one.
    buffer_size = std::max<size_t>(1, std::min<size_t>(device.getStreamMTU(stream), MAX_BUFFER_SIZE));
  } catch (const std::exception& e) {
    fmt::println(stderr, "Error: failed to set up receive stream {}. {}.", id, e.what());
    stream = nullptr;
  }
}

radio_soapy_rx_stream::~radio_soapy_rx_stream()
{
  if (stream != nullptr) {
    try {
      device.closeStream(stream);
    } catch (const std::exception& e) {
      fmt::println(stderr, "Error: failed to close receive stream {}. {}.", id, e.what());
    }
  }
}

bool radio_soapy_rx_stream::start(baseband_gateway_timestamp init_time)
{
  if (stream == nullptr) {
    return false;
  }

  stop_control.reset();
  next_ts = init_time;

  try {
    int flags = 0;
    // Without a start time, the stream starts immediately.
    long long time_ns = 0;
    if (has_hardware_time && init_time != 0) {
      flags   = SOAPY_SDR_HAS_TIME;
      time_ns = soapy_samples_to_ns(init_time, srate_Hz);
    }
    int ret = device.activateStream(stream, flags, time_ns);
    if (ret != 0) {
      fmt::println("Error: failed to start receive stream {}. {}.", id, SoapySDR_errToStr(ret));
      return false;
    }
  } catch (const std::exception& e) {
    fmt::println("Error: failed to start receive stream {}. {}.", id, e.what());
    return false;
  }

  return true;
}

baseband_gateway_receiver::metadata radio_soapy_rx_stream::receive(baseband_gateway_buffer_writer& data)
{
  metadata ret = {};

  auto token = stop_control.get_token();
  if (OCUDU_UNLIKELY(token.is_stop_requested())) {
    for (unsigned i = 0, e = data.get_nof_channels(); i != e; ++i) {
      ocuduvec::zero(data[i]);
    }
    ret.ts = next_ts;
    return ret;
  }

  ocudu_assert(data.get_nof_channels() == nof_channels, "Number of channels does not match.");

  const unsigned nof_samples        = data.get_nof_samples();
  unsigned       nof_rxd_samples    = 0;
  unsigned       nof_timeouts       = 0;
  bool           is_first_timestamp = true;

  while (nof_rxd_samples < nof_samples) {
    static_vector<void*, RADIO_MAX_NOF_CHANNELS> ptrs;
    for (unsigned ch = 0; ch != nof_channels; ++ch) {
      ptrs.push_back(data[ch].data() + nof_rxd_samples);
    }

    int       flags   = 0;
    long long time_ns = 0;
    int       n       = 0;
    try {
      n = device.readStream(stream, ptrs.data(), nof_samples - nof_rxd_samples, flags, time_ns, RECEIVE_TIMEOUT_US);
    } catch (const std::exception& e) {
      fmt::println(stderr, "Error: failed receiving samples. {}.", e.what());
      return ret;
    }

    if (n > 0) {
      // Keep the timestamp of the first block. The rest of the buffer is considered contiguous.
      uint64_t block_ts = ((flags & SOAPY_SDR_HAS_TIME) != 0) ? soapy_ns_to_samples(time_ns, srate_Hz) : next_ts;
      if (is_first_timestamp) {
        ret.ts             = block_ts;
        is_first_timestamp = false;
      }
      next_ts = block_ts + n;
      nof_rxd_samples += n;
      nof_timeouts = 0;
      continue;
    }

    radio_event_notifier::event_description event = {.stream_id  = id,
                                                     .channel_id = std::nullopt,
                                                     .source     = radio_event_source::RECEIVE,
                                                     .type       = radio_event_type::UNDEFINED,
                                                     .timestamp  = std::nullopt};
    switch (n) {
      case SOAPY_SDR_TIMEOUT:
        if (++nof_timeouts >= MAX_NOF_TIMEOUTS) {
          fmt::println("Error: exceeded maximum number of timed out receive calls.");
          return ret;
        }
        break;
      case SOAPY_SDR_OVERFLOW:
        event.type = radio_event_type::OVERFLOW;
        break;
      case SOAPY_SDR_TIME_ERROR:
        event.type = radio_event_type::LATE;
        break;
      default:
        event.type = radio_event_type::OTHER;
        break;
    }

    if (event.type != radio_event_type::UNDEFINED) {
      notifier.on_radio_rt_event(event);
    }
  }

  if (is_first_timestamp) {
    ret.ts = next_ts;
  }

  return ret;
}

bool radio_soapy_rx_stream::stop()
{
  stop_control.stop();

  if (stream == nullptr) {
    return true;
  }

  try {
    int ret = device.deactivateStream(stream, 0, 0);
    if (ret != 0) {
      fmt::println("Error: failed to stop receive stream {}. {}.", id, SoapySDR_errToStr(ret));
      return false;
    }
  } catch (const std::exception& e) {
    fmt::println("Error: failed to stop receive stream {}. {}.", id, e.what());
    return false;
  }

  return true;
}
