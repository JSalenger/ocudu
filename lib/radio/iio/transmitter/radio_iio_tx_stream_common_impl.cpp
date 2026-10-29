// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "../helpers/iio_helper_functions.h"
#include "../helpers/iio_tx_block_alignment.h"
#include "../iio_constants.h"
#include "../radio_iio_phy_device.h"
#include "radio_iio_tx_stream.h"
#include "ocudu/gateways/baseband/buffer/baseband_gateway_buffer_reader.h"
#include "ocudu/gateways/baseband/buffer/baseband_gateway_buffer_reader_view.h"
#include "ocudu/radio/radio_event_notifier.h"
#include "ocudu/support/compiler.h"
#include "ocudu/support/error_handling.h"

using namespace ocudu;

/// Number of transmitted blocks between consecutive FPGA register polls.
constexpr unsigned underflow_poll_period_blocks = 1000;

::iio_channel* radio_iio_tx_stream::find_stream_channel(unsigned channel_index) const
{
  // Try first the voltage<N> channel.
  auto tx_channel = find_voltage_channel(tx_device, channel_index, true);
  if (tx_channel.has_value()) {
    return *tx_channel;
  }
  logger.warning("{}", tx_channel.error());

  // On failure fall back to an altvoltage<N> channel.
  tx_channel = find_altvoltage_channel(tx_device, channel_index);
  if (!tx_channel.has_value()) {
    logger.warning("{}", tx_channel.error());
    return nullptr;
  }
  return *tx_channel;
}

void radio_iio_tx_stream::transmit(const baseband_gateway_buffer_reader&        data,
                                   const baseband_gateway_transmitter_metadata& metadata)
{
  auto token = stop_control.get_token();
  if (OCUDU_UNLIKELY(token.is_stop_requested())) {
    return;
  }

  if (state.load() == tx_states::STOP) {
    return;
  }

  if (state.load() != tx_states::STREAMING) {
    // Attempt to transition to STREAMING. Will fail if the current state is not SUCCESSFUL_INIT.
    auto expected_state = tx_states::SUCCESSFUL_INIT;
    bool success        = state.compare_exchange_weak(expected_state, tx_states::STREAMING);
    if (!success) {
      return;
    }
  }

  const unsigned nof_data_samples = data.get_nof_samples();
  // FPGA timestamp of the first input sample.
  const baseband_gateway_timestamp tx_ts    = timeline.to_fpga(metadata.ts);
  unsigned                         consumed = 0;

  while (consumed != nof_data_samples) {
    // If there is no data in the alignment buffer or previous block of data is fully consumed, fetch a fresh block from
    // the streaming device.
    if (alignment_buffer.empty() || alignment_buffer.exhausted()) {
      baseband_gateway_timestamp block_start = tx_ts + consumed;
      if (block_alignment_enabled) {
        std::optional<baseband_gateway_timestamp> previous_block_end;
        if (!alignment_buffer.empty()) {
          previous_block_end = alignment_buffer.current_ts();
        }
        block_start = get_aligned_tx_block_start(
            tx_ts + consumed, nof_data_samples - consumed, tx_buffer_size, previous_block_end);
      }
      if (!try_fetching_next_block(block_start)) {
        return;
      }
    }

    // Get a view of the input buffer for the remaining number of samples.
    baseband_gateway_buffer_reader_view input(data, consumed, nof_data_samples - consumed);

    // Append as many input samples as fits into the alignment buffer.
    consumed += alignment_buffer.append(input, tx_ts + consumed);
  }

  // Push the block as soon as it is full instead of waiting for the next transmission. The next block is contiguous.
  if (block_alignment_enabled && alignment_buffer.exhausted()) {
    if (!try_fetching_next_block(alignment_buffer.current_ts())) {
      return;
    }
  }

  // Polls the Timestamping DAC FIFO status register and notifies a 'late' event if its bit is set.
  if (fpga_status_reader.is_tx_packet_late()) {
    metrics_collector.on_late_flag();
    notify_late();
  }
  // Poll the DMA 'underflow' bit.
  poll_underflow();
}

bool radio_iio_tx_stream::try_fetching_next_block(baseband_gateway_timestamp start_timestamp)
{
  // Acquiring a new block pushes the current one, if any.
  if (!alignment_buffer.empty()) {
    metrics_collector.on_block_pushed(alignment_buffer.block_start_ts());
  }

  iio_time_execution_measurer meas = metrics_collector.create_time_execution_measurer();
  if (!acquire_next_block(start_timestamp)) {
    return false;
  }
  metrics_collector.on_block_acquired(meas.stop());
  return true;
}

void radio_iio_tx_stream::notify_underflow() const
{
  radio_event_notifier::event_description event;
  event.source = radio_event_source::TRANSMIT;
  event.type   = radio_event_type::UNDERFLOW;
  notifier.on_radio_rt_event(event);
}

void radio_iio_tx_stream::notify_late() const
{
  radio_event_notifier::event_description event;
  event.source = radio_event_source::TRANSMIT;
  event.type   = radio_event_type::LATE;
  notifier.on_radio_rt_event(event);
}

void radio_iio_tx_stream::poll_underflow()
{
  if (blocks_since_poll < underflow_poll_period_blocks) {
    return;
  }
  blocks_since_poll = 0;

  if (fpga_status_reader.is_tx_dma_underflow(tx_device)) {
    notify_underflow();
  }
}

void radio_iio_tx_stream::stop()
{
  // Mark the stream stopped.
  state.store(tx_states::STOP);

  // Cancel streaming (i.e., unblock a transmit method currently pushing a block).
  cancel();

  // Block and wait until the transmission is fully stopped.
  stop_control.stop();
}
