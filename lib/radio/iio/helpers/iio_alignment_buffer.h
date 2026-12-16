// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "iio_rx_block_view.h"
#include "ocudu/adt/complex.h"
#include "ocudu/adt/span.h"
#include "ocudu/gateways/baseband/baseband_gateway_timestamp.h"
#include "ocudu/gateways/baseband/buffer/baseband_gateway_buffer_reader.h"
#include "ocudu/gateways/baseband/buffer/baseband_gateway_buffer_writer.h"
#include "ocudu/ocuduvec/copy.h"
#include "ocudu/ocuduvec/zero.h"
#include "ocudu/support/error_handling.h"
#include "ocudu/support/ocudu_assert.h"

namespace ocudu {

/// \brief Non-owning, zero-copy view over a single IIO DMA block payload. It bridges a fixed-size DMA block payload
/// to arbitrary per-call sample counts.
///
/// The caller loads the current block's payload via \ref load_block, without copying it, since the buffer holds a
/// non-owning \c span.
/// It can then drain the block with \ref read (RX path) until it becomes empty, or fill it with \ref append (TX path)
/// until the buffer is full, at which point a new block must be loaded.
///
/// \note Currently limited to SISO only.
class iio_alignment_buffer
{
public:
  explicit iio_alignment_buffer(unsigned nof_ports_) : nof_ports(nof_ports_)
  {
    // TODO: remove and extend the class to support MIMO.
    report_error_if_not(nof_ports == 1u, "Alignment buffer currently supports SISO only");
  }

  /// Loads a new block payload and its base timestamp (the timestamp of the first sample).
  void load_block(span<ci16_t> data, baseband_gateway_timestamp base_timestamp)
  {
    load_block(iio_rx_block_view{.first = data, .second = {}}, base_timestamp);
  }

  /// \brief Loads a received block payload made of two contiguous-in-time segments and its base timestamp.
  ///
  /// It is used on the receive path when the packet header is embedded in the block, to skip it without copying.
  /// \note Only \ref read supports a non-empty second segment.
  void load_block(const iio_rx_block_view& view, baseband_gateway_timestamp base_timestamp)
  {
    payload_first          = view.first;
    payload_second         = view.second;
    buffer_start_timestamp = base_timestamp;
    offset                 = 0u;
  }

  /// Returns the timestamp of the sample at the current read/write position.
  [[nodiscard]] baseband_gateway_timestamp get_current_ts() const { return buffer_start_timestamp + offset; }

  /// Returns the timestamp of the first sample of the current block.
  [[nodiscard]] baseband_gateway_timestamp get_block_start_ts() const { return buffer_start_timestamp; }

  /// \brief Reads the contents of the current block.
  ///
  /// Copies up to \c output's capacity from the current block into \c output, advancing the read offset and clearing
  /// the buffer once the block is fully read.
  ///
  /// \return The number of samples copied into \c output.
  unsigned read(baseband_gateway_buffer_writer& output)
  {
    // TODO: replace with MIMO support.
    // Approach 1: deinterleave the input containing data for both ports, write them to the output per-port buffer.
    // Approach 2: create one sub-stream per port, if possible, call load_block per port, then read data for a port.
    static constexpr unsigned i_port = 0u;

    ocudu_assert(output.get_nof_samples() > 0, "Output size cannot be zero.");
    ocudu_assert(output.get_nof_channels() == nof_ports,
                 "The number of output ports (i.e., {}) does not match the number of buffer ports (i.e. {}).",
                 output.get_nof_channels(),
                 nof_ports);
    ocudu_assert(!is_empty(), "Attempting to read samples from an empty buffer.");

    // Select the minimum among the samples to process and the number of stored samples that have not been read.
    unsigned nof_available_samples = get_size() - offset;
    unsigned count                 = get_available_nof_samples(output.get_nof_samples());

    // Select view of the output samples.
    span<ci16_t> temp_buffer_dst = output.get_channel_buffer(i_port).first(count);

    // Copy from the first segment, then continue with the second one.
    unsigned nof_first = (offset < payload_first.size()) ? std::min<unsigned>(count, payload_first.size() - offset) : 0;
    if (nof_first != 0) {
      ocuduvec::copy(temp_buffer_dst.first(nof_first), payload_first.subspan(offset, nof_first));
    }
    if (nof_first != count) {
      ocuduvec::copy(temp_buffer_dst.last(count - nof_first),
                     payload_second.subspan(offset + nof_first - payload_first.size(), count - nof_first));
    }
    advance(count);

    // Clear the buffer if all available samples have been read.
    if (count == nof_available_samples) {
      clear();
    }

    // Return the number of read samples.
    return count;
  }

  /// \brief Appends input samples into the current block, handling TX discontinuities.
  ///
  /// If the size of the alignment buffer is smaller than the input buffer, samples are copied until the alignment
  /// buffer is full. If the size of the alignment buffer is larger than the input buffer, all samples are copied into
  /// the alignment buffer, and subsequent calls to this method will write into the remaining alignment buffer samples
  /// until the buffer is full.
  ///
  /// - If the timestamp is contiguous, it copies as many input samples as fit and returns the number consumed.
  /// - If the input timestamp doesn't align with the last written one, the block must be zero-padded:
  ///   - Input TS is behind the write offset (late): the whole input is dropped, returning \c input.get_nof_samples().
  ///   - Input TS is ahead of the write offset (gap): zero-padding samples are added, bounded by the remaining block
  ///   space. If the padding fills the block, the method returns 0 so the caller acquires the next block.
  unsigned append(const baseband_gateway_buffer_reader& input, baseband_gateway_timestamp input_ts)
  {
    // TODO: replace with MIMO support - see the comments in \ref read method.
    static constexpr unsigned i_port = 0u;

    ocudu_assert(!is_empty(), "Cannot append to an empty buffer.");
    ocudu_assert(input.get_nof_channels() == nof_ports,
                 "The number of input ports (i.e., {}) does not match the number of buffer ports (i.e. {}).",
                 input.get_nof_channels(),
                 nof_ports);

    // Late input: drop it entirely, don't copy samples that are still on-time, as this may stall the caller eventually.
    if (input_ts < get_current_ts()) {
      return input.get_nof_samples();
    }

    // Input is ahead of the current write position: fill the gap by zero-padding within the current block only.
    if (input_ts > get_current_ts()) {
      unsigned pad = static_cast<unsigned>(std::min<baseband_gateway_timestamp>(
          input_ts - get_current_ts(), static_cast<baseband_gateway_timestamp>(get_size() - offset)));
      ocuduvec::zero(get_view(pad));
      advance(pad);

      // The padding filled the block: defer the remaining gap to the next block's header.
      if (is_exhausted()) {
        return 0;
      }
    }

    // Contiguous: copy as many input samples as fit in the current block.
    unsigned n = get_available_nof_samples(input.get_nof_samples());
    ocuduvec::copy(get_view(n), input.get_channel_buffer(i_port).first(n));
    advance(n);
    return n;
  }

  /// Returns the number of contiguous samples available in the current block, capped at \c requested.
  [[nodiscard]] unsigned get_available_nof_samples(unsigned requested) const
  {
    unsigned remaining = get_size() - offset;
    return std::min(requested, remaining);
  }

  /// Returns a view of the next \c count samples in the current block. Only valid for single-segment blocks.
  [[nodiscard]] span<ci16_t> get_view(unsigned count) const
  {
    ocudu_assert(!is_empty(), "Cannot get a view of an empty buffer.");
    ocudu_assert(payload_second.empty(), "Views are not supported for blocks with two segments.");
    return payload_first.subspan(offset, count);
  }

  /// Clears the pointer to a data buffer.
  void clear() { load_block(iio_rx_block_view{.first = {}, .second = {}}, 0u); }

  /// Advances the current read/write offset by \c count samples.
  void advance(unsigned count) { offset += count; }

  /// Returns \c true when the current block payload has been fully used.
  [[nodiscard]] bool is_exhausted() const { return offset == get_size(); }

  /// Returns \c true if the buffer is empty, \c false otherwise.
  [[nodiscard]] bool is_empty() const { return payload_first.data() == nullptr; }

private:
  /// Returns the total number of samples of the current block.
  [[nodiscard]] unsigned get_size() const { return payload_first.size() + payload_second.size(); }

  /// View of the current block's payload (samples after the header), or its first segment.
  span<ci16_t> payload_first;
  /// Second segment of the current block's payload. Empty unless the block has an embedded header.
  span<ci16_t> payload_second;
  /// Offset, in samples, from the start of the payload. Used for getting a view of available samples.
  unsigned offset = 0;
  /// Number of ports of the buffer.
  unsigned nof_ports = 0;
  /// Timestamp of the first payload sample of the current block.
  baseband_gateway_timestamp buffer_start_timestamp = 0;
};

} // namespace ocudu
