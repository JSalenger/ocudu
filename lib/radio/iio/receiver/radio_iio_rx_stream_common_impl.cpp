// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "../helpers/iio_helper_functions.h"
#include "../radio_iio_phy_device.h"
#include "radio_iio_rx_stream.h"
#include "ocudu/gateways/baseband/buffer/baseband_gateway_buffer_writer.h"
#include "ocudu/gateways/baseband/buffer/baseband_gateway_buffer_writer_view.h"
#include "ocudu/radio/radio_event_notifier.h"
#include "ocudu/support/compiler.h"
#include "ocudu/support/error_handling.h"

using namespace ocudu;

/// Number of transmitted blocks between consecutive FPGA register polls.
constexpr unsigned overflow_poll_period_blocks = 1000;

::iio_channel* radio_iio_rx_stream::find_stream_channel(unsigned channel_index) const
{
  // Try first the voltage<N> channel.
  auto rx_channel = find_voltage_channel(rx_device, channel_index, false);
  if (rx_channel.has_value()) {
    return *rx_channel;
  }
  logger.warning("{}", rx_channel.error());

  // On failure fall back to an altvoltage<N> channel.
  rx_channel = find_altvoltage_channel(rx_device, channel_index, false);
  if (!rx_channel.has_value()) {
    logger.warning("{}", rx_channel.error());
    return nullptr;
  }
  return *rx_channel;
}

baseband_gateway_receiver::metadata radio_iio_rx_stream::receive(baseband_gateway_buffer_writer& data)
{
  metadata ret_md = {};

  auto token = stop_control.get_token();
  if (OCUDU_UNLIKELY(token.is_stop_requested())) {
    return ret_md;
  }

  // Do nothing if the stream has not started.
  if (state.load() != rx_states::STREAMING) {
    return ret_md;
  }

  unsigned writing_offset     = 0;
  unsigned nof_output_samples = data.get_nof_samples();

  ocudu_assert(nof_output_samples != 0, "The baseband buffer number of samples cannot be zero.");

  while (writing_offset != nof_output_samples) {
    // If there is no data in the alignment buffer, generate new data by fetch a fresh block from the streaming device.
    if (alignment_buffer.empty()) {
      if (!acquire_next_block()) {
        return ret_md;
      }
    }

    // Capture the timestamp of the first delivered sample.
    auto current_timestamp = alignment_buffer.current_ts();
    if (writing_offset == 0) {
      ret_md.ts = current_timestamp;
    }

    // Remaining samples to write to the output.
    unsigned remaining_samples = nof_output_samples - writing_offset;

    // Get a view of the output buffer for the remaining number of samples.
    baseband_gateway_buffer_writer_view data_writer(data, writing_offset, remaining_samples);

    // The output buffer view will not be filled entirely if there are not enough samples in the buffer.
    unsigned read_count = alignment_buffer.read(data_writer);

    // Increment writing offset.
    writing_offset += read_count;
  }

  poll_overflow();
  return ret_md;
}

void radio_iio_rx_stream::notify_overflow() const
{
  radio_event_notifier::event_description event;
  event.source = radio_event_source::RECEIVE;
  event.type   = radio_event_type::OVERFLOW;
  notifier.on_radio_rt_event(event);
}

void radio_iio_rx_stream::poll_overflow()
{
  if (blocks_since_poll < overflow_poll_period_blocks) {
    return;
  }
  blocks_since_poll = 0;

  if (fpga_status_checker.is_rx_dma_overflow(rx_device)) {
    notify_overflow();
  }
}

void radio_iio_rx_stream::start(baseband_gateway_timestamp init_time)
{
  // Arm the stream.
  start();
  // Record the base timeline and begin delivering samples.
  software_ts = init_time;
  state.store(rx_states::STREAMING);
}

void radio_iio_rx_stream::stop()
{
  // Mark the stream stopped.
  state.store(rx_states::STOP);

  // Cancel streaming and unblock the \c receive method.
  cancel();

  // Block and wait until the reception is fully stopped.
  stop_control.stop();
}
