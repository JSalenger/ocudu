// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/gateways/baseband/baseband_gateway_timestamp.h"
#include <algorithm>
#include <optional>

namespace ocudu {

/// \brief Calculates the start timestamp of a new transmit DMA block aligned with the transmit buffer boundaries.
///
/// The lower PHY transmits slot-aligned buffers. A DMA block can only be pushed once it is full, so a block that ends
/// in the middle of a buffer waits for the next buffer to be generated, losing transmit margin. This function places
/// the block so that it ends together with the input buffer: if the remaining input does not fill a block, the block
/// starts earlier and its beginning is zero-padded.
///
/// \note If the padding starts before the current FPGA time, the FPGA skips the late samples and plays the on-time
/// ones, but it still raises its late flag. At startup, a first input buffer shorter than a block (e.g., a slot shorter
/// than the DMA block) therefore causes one late event.
///
/// \param[in] input_ts           Timestamp of the first remaining input sample.
/// \param[in] nof_input_samples  Number of remaining input samples.
/// \param[in] block_size         Number of payload samples per DMA block.
/// \param[in] previous_block_end Timestamp following the last sample of the previous block, if any. The new block never
///                               starts before it.
/// \return The timestamp of the first sample of the new block.
inline baseband_gateway_timestamp
get_aligned_tx_block_start(baseband_gateway_timestamp                input_ts,
                           unsigned                                  nof_input_samples,
                           unsigned                                  block_size,
                           std::optional<baseband_gateway_timestamp> previous_block_end)
{
  baseband_gateway_timestamp start = input_ts;
  if ((nof_input_samples < block_size) && (input_ts + nof_input_samples >= block_size)) {
    start = input_ts + nof_input_samples - block_size;
  }
  if (previous_block_end.has_value()) {
    start = std::max(start, *previous_block_end);
  }
  return start;
}

} // namespace ocudu
