// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "iio_rx_block_parser.h"
#include "iio_helper_functions.h"
#include "ocudu/support/ocudu_assert.h"
#include <algorithm>

using namespace ocudu;

iio_rx_block_parser::iio_rx_block_parser(unsigned nof_payload_samples_) :
  nof_payload_samples(nof_payload_samples_), block_size(nof_payload_samples_ + iio_header_length)
{
  ocudu_assert(nof_payload_samples > 0, "The number of payload samples must not be zero.");
}

iio_rx_block_samples iio_rx_block_parser::parse(span<ci16_t> block)
{
  ocudu_assert(
      block.size() == block_size, "Invalid block size (i.e., {}), expected {} samples.", block.size(), block_size);

  // Most blocks carry the header at the last known offset.
  if (std::optional<iio_rx_block_samples> samples = try_parse_header_at(block, header_offset)) {
    return *samples;
  }

  // Search the header within the whole block.
  std::optional<unsigned> offset = find_header_offset(block);
  if (!offset.has_value()) {
    // The header is corrupted or absent. Keep the last known layout so that the header samples are not delivered as
    // payload, and return the samples without timestamp.
    nof_partial_header_samples = 0;
    return {.timestamp = std::nullopt, .payload = get_payload(block, header_offset)};
  }

  bool realigned = (*offset != header_offset);
  header_offset  = *offset;

  if (std::optional<iio_rx_block_samples> samples = try_parse_header_at(block, header_offset)) {
    samples->realigned = realigned;
    return *samples;
  }

  // The header straddles the end of the block and its end is in the next block. The samples of this block belong to the
  // previous header, which was not received entirely. Return them without timestamp and keep the beginning of the new
  // header for the next block.
  save_partial_header(block, header_offset);
  return {.timestamp = std::nullopt, .payload = get_payload(block, header_offset), .realigned = realigned};
}

std::optional<iio_rx_block_samples> iio_rx_block_parser::try_parse_header_at(span<ci16_t> block, unsigned offset)
{
  // The header is entirely contained in the block.
  if (offset <= nof_payload_samples) {
    expected<baseband_gateway_timestamp> header_ts = parse_iio_packet_header(block.subspan(offset, iio_header_length));
    if (!header_ts.has_value()) {
      return std::nullopt;
    }
    nof_partial_header_samples = 0;

    // The samples preceding the header are timestamped before the header.
    return iio_rx_block_samples{.timestamp = *header_ts - offset, .payload = get_payload(block, offset)};
  }

  // The header straddles two blocks: its beginning must have been saved from the end of the previous block.
  unsigned nof_header_samples_in_previous_block = block_size - offset;
  unsigned nof_remaining_header_samples         = iio_header_length - nof_header_samples_in_previous_block;
  if (nof_partial_header_samples != nof_header_samples_in_previous_block) {
    return std::nullopt;
  }

  // Assemble the header from the end of the previous block and the beginning of this one.
  std::array<ci16_t, iio_header_length> header = partial_header;
  std::copy_n(block.begin(), nof_remaining_header_samples, header.begin() + nof_partial_header_samples);
  expected<baseband_gateway_timestamp> header_ts = parse_iio_packet_header(header);
  if (!header_ts.has_value()) {
    return std::nullopt;
  }

  // Keep the beginning of the next header.
  save_partial_header(block, offset);

  return iio_rx_block_samples{.timestamp = *header_ts, .payload = get_payload(block, offset)};
}

std::optional<unsigned> iio_rx_block_parser::find_header_offset(span<const ci16_t> block) const
{
  for (unsigned i_sample = 0; i_sample != block_size; ++i_sample) {
    // Compare the synchronization words that fit within the block.
    unsigned nof_words = std::min<unsigned>(iio_header_words.size(), block_size - i_sample);
    bool     match     = true;
    for (unsigned i_word = 0; (i_word != nof_words) && match; ++i_word) {
      match = (get_iio_header_word(block.subspan(i_sample, nof_words), i_word) == iio_header_words[i_word]);
    }
    if (match) {
      return i_sample;
    }
  }
  return std::nullopt;
}

iio_rx_block_view iio_rx_block_parser::get_payload(span<ci16_t> block, unsigned offset) const
{
  // The header is at the beginning of the block.
  if (offset == 0) {
    return {.first = block.subspan(iio_header_length, nof_payload_samples), .second = {}};
  }

  // The samples preceding the header are contiguous with the ones following it.
  if (offset <= nof_payload_samples) {
    return {.first = block.first(offset), .second = block.last(block_size - offset - iio_header_length)};
  }

  // The header straddles two blocks: the block starts with the end of the previous header.
  unsigned nof_remaining_header_samples = offset - nof_payload_samples;
  return {.first = block.subspan(nof_remaining_header_samples, nof_payload_samples), .second = {}};
}

void iio_rx_block_parser::save_partial_header(span<const ci16_t> block, unsigned offset)
{
  span<const ci16_t> header_start = block.last(block_size - offset);
  std::copy(header_start.begin(), header_start.end(), partial_header.begin());
  nof_partial_header_samples = header_start.size();
}
