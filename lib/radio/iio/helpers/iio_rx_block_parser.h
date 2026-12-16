// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "../iio_constants.h"
#include "iio_rx_block_view.h"
#include "ocudu/adt/complex.h"
#include "ocudu/adt/span.h"
#include "ocudu/gateways/baseband/baseband_gateway_timestamp.h"
#include <array>
#include <optional>

namespace ocudu {

/// Received samples of a DMA block, in time order, after removing the embedded packet header.
struct iio_rx_block_samples {
  /// Timestamp of the first payload sample, or \c std::nullopt if no valid header was found.
  std::optional<baseband_gateway_timestamp> timestamp;
  /// Payload samples.
  iio_rx_block_view payload;
  /// True if the header position within the block changed while parsing this block.
  bool realigned = false;
};

/// \brief Locates the packet header within received DMA blocks and extracts the samples around it.
///
/// The zynq_timestamping FPGA design inserts an \ref iio_header_length sample header every
/// <tt>nof_payload_samples + iio_header_length</tt> samples. Normally each DMA block starts with the header. However,
/// the FPGA ADC packet controller may lose the packet alignment (e.g., when the DMA is starved and its input FIFO
/// overflows), after which every block carries the header at a constant offset \f$k\f$. The data stream is still valid:
/// - if \f$k \le N\f$, the block contains \f$k\f$ samples, the header and \f$N - k\f$ samples, and the first sample is
///   timestamped as the header timestamp minus \f$k\f$;
/// - if \f$k > N\f$, the header straddles two blocks; each block contains the end of the previous header, \f$N\f$
///   samples timestamped by that header, and the beginning of the next header.
///
/// The parser checks the last known offset first and only scans the whole block for the synchronization words when the
/// header is not found there. When no header is found, the samples are cut at the last known offset and returned
/// without timestamp.
///
/// \remark A header that straddles two blocks is assembled from the end of the previous block. If a block is lost in
/// between, the beginning of one header is joined with the end of the next one. When the timestamp is entirely in the
/// current block (\f$k \ge N + 2\f$) the header is still correct. At \f$k = N + 1\f$ the timestamp LSBs come from the
/// previous header, so the samples of the block following the loss are timestamped one block earlier. The continuity
/// check does not detect it on that block, only on the next one, whose header is assembled correctly.
class iio_rx_block_parser
{
public:
  /// Creates a parser for blocks of \c nof_payload_samples_ samples plus the header.
  explicit iio_rx_block_parser(unsigned nof_payload_samples_);

  /// \brief Parses a received DMA block.
  ///
  /// \param[in] block DMA block of <tt>nof_payload_samples + iio_header_length</tt> samples.
  /// \return The block samples, which always amount to \c nof_payload_samples.
  iio_rx_block_samples parse(span<ci16_t> block);

  /// Returns the current header offset, in samples, from the beginning of the block.
  [[nodiscard]] unsigned get_header_offset() const { return header_offset; }

private:
  /// Tries to parse the header at the given offset. Returns \c std::nullopt if it is not found there.
  [[nodiscard]] std::optional<iio_rx_block_samples> try_parse_header_at(span<ci16_t> block, unsigned offset);

  /// \brief Returns the offset of the first header in the block.
  ///
  /// A header starting near the end of the block is accepted if the synchronization words that fit match.
  [[nodiscard]] std::optional<unsigned> find_header_offset(span<const ci16_t> block) const;

  /// Returns the payload samples of a block whose header is at the given offset.
  [[nodiscard]] iio_rx_block_view get_payload(span<ci16_t> block, unsigned offset) const;

  /// Saves the beginning of a header that straddles the end of the block.
  void save_partial_header(span<const ci16_t> block, unsigned offset);

  /// Number of payload samples per block.
  unsigned nof_payload_samples = 0;
  /// Number of samples per block, including the header.
  unsigned block_size = 0;
  /// Current header offset within the block.
  unsigned header_offset = 0;
  /// Header samples carried over from the end of the previous block.
  std::array<ci16_t, iio_header_length> partial_header = {};
  /// Number of valid samples in \c partial_header.
  unsigned nof_partial_header_samples = 0;
};

} // namespace ocudu
