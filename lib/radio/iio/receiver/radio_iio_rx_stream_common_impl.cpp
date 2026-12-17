// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "../helpers/iio_helper_functions.h"
#include "../helpers/iio_timeline.h"
#include "radio_iio_rx_stream.h"
#include "ocudu/gateways/baseband/buffer/baseband_gateway_buffer_writer.h"
#include "ocudu/gateways/baseband/buffer/baseband_gateway_buffer_writer_view.h"
#include "ocudu/radio/radio_event_notifier.h"
#include "ocudu/support/compiler.h"
#include "ocudu/support/ocudu_assert.h"
#include "fmt/base.h"

using namespace ocudu;

/// Number of received blocks between consecutive FPGA register polls.
static constexpr unsigned overflow_poll_period_blocks = 1000;

::iio_channel* radio_iio_rx_stream::find_stream_channel(unsigned channel_index) const
{
  // Try first the voltage<N> channel.
  expected<::iio_channel*, std::string> rx_channel = find_voltage_channel(rx_device, channel_index, /*is_tx=*/false);
  if (rx_channel.has_value()) {
    return *rx_channel;
  }
  logger.warning("{}", rx_channel.error());

  // On failure fall back to an altvoltage<N> channel.
  rx_channel = find_altvoltage_channel(rx_device, channel_index, /*is_tx=*/false);
  if (!rx_channel.has_value()) {
    logger.warning("{}", rx_channel.error());
    return nullptr;
  }
  return *rx_channel;
}

baseband_gateway_receiver::metadata radio_iio_rx_stream::receive(baseband_gateway_buffer_writer& data)
{
  metadata ret_md = {};

  rt_stop_event_token token = stop_control.get_token();
  if (OCUDU_UNLIKELY(token.is_stop_requested())) {
    return ret_md;
  }

  // Do nothing if the stream has not started.
  if (state.load() != rx_states::streaming) {
    return ret_md;
  }

  unsigned writing_offset     = 0;
  unsigned nof_output_samples = data.get_nof_samples();
  // FPGA timestamp of the first delivered sample.
  baseband_gateway_timestamp first_fpga_ts = 0;

  ocudu_assert(nof_output_samples != 0, "The baseband buffer number of samples cannot be zero.");

  while (writing_offset != nof_output_samples) {
    // If there is no data in the alignment buffer, generate new data by fetching a fresh block from the streaming
    // device.
    if (alignment_buffer.is_empty() && !try_fetching_next_block()) {
      return ret_md;
    }

    // Capture the timestamp of the first delivered sample, converted to the baseband timeline.
    if (writing_offset == 0) {
      first_fpga_ts = alignment_buffer.get_current_ts();
      ret_md.ts     = timeline.to_baseband(first_fpga_ts);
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

  metrics_collector.on_samples_delivered(first_fpga_ts + nof_output_samples, ret_md.ts % rx_buffer_size);

  poll_overflow();
  return ret_md;
}

void radio_iio_rx_stream::load_received_block(span<ci16_t> block)
{
  iio_rx_block_samples samples = block_parser.parse(block);

  // The FPGA ADC packet controller lost the packet alignment, the header is now at a different position in the block.
  if (samples.realigned) {
    unsigned header_offset = block_parser.get_header_offset();
    metrics_collector.on_realignment(header_offset);
    logger.warning("[IIO] RX packet header realigned to sample offset {} within the DMA block.", header_offset);
  }

  baseband_gateway_timestamp base_ts = software_ts.value_or(0);
  // A missing header (corrupted sync words or the header end not received yet) notifies an overflow and falls back to
  // the next expected timestamp.
  if (samples.timestamp) {
    base_ts = *samples.timestamp;
    // Check whether a received timestamp jumps away from the expected contiguous value.
    // In this case, notify an overflow and resync the time.
    rx_block_status status = check_rx_block_continuity(base_ts, software_ts, rx_buffer_size);
    if (status.overflow) {
      notify_overflow();
      logger.debug("Overflow, [received_ts={}, expected_ts={}, rx_buffer_size={}]",
                   base_ts,
                   software_ts.value_or(0),
                   rx_buffer_size);
    }
    software_ts = status.next_expected;
  } else {
    // Warn only when the header goes missing, not on every block without it.
    if (last_block_had_header) {
      logger.warning(
          "[IIO] RX packet header not found, falling back to the expected timestamp and notifying overflows.");
    }
    notify_overflow();
    software_ts = base_ts + rx_buffer_size;
  }
  last_block_had_header = samples.timestamp.has_value();

  // The timeline offset is only computed at start. A later loss of samples that is not a multiple of the block size
  // moves the blocks off the slot grid, which delays the transmission of each slot for the rest of the run.
  if (blocks_on_slot_grid && (timeline.to_baseband(base_ts) % rx_buffer_size != 0)) {
    blocks_on_slot_grid = false;
    logger.warning("[IIO] RX blocks no longer start on the slot grid, they start at sample {} of the {}-sample grid. "
                   "The transmit margin is reduced for the rest of the run.",
                   timeline.to_baseband(base_ts) % rx_buffer_size,
                   rx_buffer_size);
  }

  // Load the block samples into the alignment buffer.
  alignment_buffer.load_block(samples.payload, base_ts);
}

bool radio_iio_rx_stream::try_fetching_next_block()
{
  iio_time_execution_measurer meas = metrics_collector.create_time_execution_measurer();
  if (!acquire_next_block()) {
    return false;
  }
  metrics_collector.on_block_acquired(meas.stop());
  return true;
}

void radio_iio_rx_stream::notify_overflow()
{
  metrics_collector.on_overflow();

  notifier.on_radio_rt_event(radio_event_notifier::event_description{.stream_id  = std::nullopt,
                                                                     .channel_id = std::nullopt,
                                                                     .source     = radio_event_source::RECEIVE,
                                                                     .type       = radio_event_type::OVERFLOW,
                                                                     .timestamp  = std::nullopt});
}

void radio_iio_rx_stream::poll_overflow()
{
  if (blocks_since_poll < overflow_poll_period_blocks) {
    return;
  }
  blocks_since_poll = 0;

  if (fpga_status_reader.is_rx_dma_overflow(*rx_device)) {
    notify_overflow();
  }
}

void radio_iio_rx_stream::start(baseband_gateway_timestamp init_time)
{
  // Arm the stream and wait for the first block.
  span<ci16_t> first_block = start_streaming();

  // The stream stays out of the streaming state, so the receive method delivers no samples.
  if (first_block.empty()) {
    // A stop request cancels the stream while waiting for the first block, which is not a failure.
    if (state.load() != rx_states::stop) {
      fmt::print("[IIO] Failed to start the RX stream.\n");
    }
    return;
  }

  // A failed parsing (corrupted sync words or a header split across the first two blocks) won't produce a valid
  // timestamp. Otherwise, the timestamp is the one of the first payload sample.
  iio_rx_block_samples first_samples = block_parser.parse(first_block);
  if (first_samples.realigned) {
    unsigned header_offset = block_parser.get_header_offset();
    metrics_collector.on_realignment(header_offset);
    logger.warning("[IIO] RX packet header found at sample offset {} within the DMA block.", header_offset);
  }

  // With the zynq timestamping FPGA design, the initial time is computed from the timestamp of the first block and
  // 'init_time' is ignored.
  if (std::optional<baseband_gateway_timestamp> init_time_from_fpga = first_samples.timestamp; init_time_from_fpga) {
    logger.debug("[IIO] Timestamp retrieved from FPGA={}", *init_time_from_fpga);
    // The first block is discarded, the next one starts one block later.
    init_time = *init_time_from_fpga + rx_buffer_size;

    // The received blocks start at this phase of the lower PHY slot grid, which is set by the random time at which the
    // DMA starts. Shift the baseband timeline so that the blocks start on the grid, otherwise the transmission of each
    // slot is delayed by the phase. The shift is only computed here, so a later loss of samples moves the blocks off
    // the grid again.
    baseband_gateway_timestamp block_phase = *init_time_from_fpga % rx_buffer_size;
    if (block_alignment_enabled) {
      timeline.set_offset(block_phase);
      blocks_on_slot_grid = true;
      logger.info("[IIO] RX blocks start at sample {} of the {}-sample slot grid, baseband timeline shifted by {} "
                  "samples.",
                  block_phase,
                  rx_buffer_size,
                  block_phase);
    } else {
      logger.info("[IIO] RX blocks start at sample {} of the {}-sample slot grid, timeline alignment disabled.",
                  block_phase,
                  rx_buffer_size);
    }
  } else {
    logger.warning("[IIO] The first RX block carries no complete packet header. Setting the initial timestamp to {}{}.",
                   init_time,
                   block_alignment_enabled ? ", the RX blocks are not aligned with the slot grid" : "");
  }
  // The software timestamp continues the FPGA time of the received blocks.
  software_ts = init_time;
  state.store(rx_states::streaming);
}

void radio_iio_rx_stream::stop()
{
  // Mark the stream stopped.
  state.store(rx_states::stop);

  // Cancel streaming and unblock the \c receive method.
  cancel();

  // Block and wait until the reception is fully stopped.
  stop_control.stop();
}
