// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "../helpers/iio_helper_functions.h"
#include "../helpers/iio_timeline.h"
#include "../helpers/iio_tx_block_alignment.h"
#include "../radio_iio_phy_device.h"
#include "radio_iio_tx_stream.h"
#include "ocudu/gateways/baseband/buffer/baseband_gateway_buffer_reader.h"
#include "ocudu/gateways/baseband/buffer/baseband_gateway_buffer_reader_view.h"
#include "ocudu/radio/radio_event_notifier.h"
#include "ocudu/support/compiler.h"

using namespace ocudu;

/// Number of transmitted blocks between consecutive FPGA register polls.
static constexpr unsigned underflow_poll_period_blocks = 1000;

::iio_channel* radio_iio_tx_stream::find_stream_channel(unsigned channel_index) const
{
  // Try first the voltage<N> channel.
  expected<::iio_channel*, std::string> tx_channel = find_voltage_channel(tx_device, channel_index, /*is_tx=*/true);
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
  rt_stop_event_token token = stop_control.get_token();
  if (OCUDU_UNLIKELY(token.is_stop_requested())) {
    return;
  }

  if (!try_start_streaming()) {
    return;
  }

  unsigned nof_data_samples = data.get_nof_samples();
  // FPGA timestamp of the first input sample.
  baseband_gateway_timestamp tx_ts    = timeline.to_fpga(metadata.ts);
  unsigned                   consumed = 0;

  while (consumed != nof_data_samples) {
    // If there is no data in the alignment buffer or previous block of data is fully consumed, fetch a fresh block from
    // the streaming device.
    if (alignment_buffer.is_empty() || alignment_buffer.is_exhausted()) {
      if (!try_fetching_next_block(compute_next_block_start(tx_ts + consumed, nof_data_samples - consumed))) {
        return;
      }
    }

    // Get a view of the input buffer for the remaining number of samples.
    baseband_gateway_buffer_reader_view input(data, consumed, nof_data_samples - consumed);

    // Append as many input samples as fits into the alignment buffer.
    consumed += alignment_buffer.append(input, tx_ts + consumed);
  }

  // Push the block as soon as it is full instead of waiting for the next transmission. The next block is contiguous.
  if (block_alignment_enabled && alignment_buffer.is_exhausted()) {
    if (!try_fetching_next_block(alignment_buffer.get_current_ts())) {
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

bool radio_iio_tx_stream::try_start_streaming()
{
  tx_states current_state = state.load();
  if (current_state == tx_states::streaming) {
    return true;
  }
  if (current_state == tx_states::stop) {
    return false;
  }

  // The transition fails if the stream is not in the successful_init state.
  tx_states expected_state = tx_states::successful_init;
  return state.compare_exchange_weak(expected_state, tx_states::streaming);
}

baseband_gateway_timestamp radio_iio_tx_stream::compute_next_block_start(baseband_gateway_timestamp first_sample_ts,
                                                                         unsigned nof_pending_samples) const
{
  if (!block_alignment_enabled) {
    return first_sample_ts;
  }

  std::optional<baseband_gateway_timestamp> previous_block_end;
  if (!alignment_buffer.is_empty()) {
    previous_block_end = alignment_buffer.get_current_ts();
  }
  return get_aligned_tx_block_start(first_sample_ts, nof_pending_samples, tx_buffer_size, previous_block_end);
}

bool radio_iio_tx_stream::try_fetching_next_block(baseband_gateway_timestamp start_timestamp)
{
  // Acquiring a new block pushes the current one, if any.
  if (!alignment_buffer.is_empty()) {
    metrics_collector.on_block_pushed(alignment_buffer.get_block_start_ts());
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
  notifier.on_radio_rt_event(radio_event_notifier::event_description{.stream_id  = std::nullopt,
                                                                     .channel_id = std::nullopt,
                                                                     .source     = radio_event_source::TRANSMIT,
                                                                     .type       = radio_event_type::UNDERFLOW,
                                                                     .timestamp  = std::nullopt});
}

void radio_iio_tx_stream::notify_late() const
{
  notifier.on_radio_rt_event(radio_event_notifier::event_description{.stream_id  = std::nullopt,
                                                                     .channel_id = std::nullopt,
                                                                     .source     = radio_event_source::TRANSMIT,
                                                                     .type       = radio_event_type::LATE,
                                                                     .timestamp  = std::nullopt});
}

void radio_iio_tx_stream::poll_underflow()
{
  if (blocks_since_poll < underflow_poll_period_blocks) {
    return;
  }
  blocks_since_poll = 0;

  if (fpga_status_reader.is_tx_dma_underflow(*tx_device)) {
    notify_underflow();
  }
}

void radio_iio_tx_stream::stop()
{
  // Mark the stream stopped.
  state.store(tx_states::stop);

  // Cancel streaming (i.e., unblock a transmit method currently pushing a block).
  cancel();

  // Block and wait until the transmission is fully stopped.
  stop_control.stop();
}
