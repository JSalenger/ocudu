// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

/// \file
/// \brief Unit tests for the IIO transmit DMA block alignment and the IIO timeline.

#include "helpers/iio_timeline.h"
#include "helpers/iio_tx_block_alignment.h"
#include "gtest/gtest.h"

using namespace ocudu;

/// Number of payload samples per DMA block used by the tests.
static constexpr unsigned block_size = 7680;
/// Timestamp of the first input sample used by the tests.
static constexpr baseband_gateway_timestamp input_ts = 100000;
/// Number of samples of a partial input buffer, smaller than a block.
static constexpr unsigned nof_partial_samples = 3000;

TEST(IioTxBlockAlignment, FullBufferStartsAtInput)
{
  ASSERT_EQ(get_aligned_tx_block_start(input_ts, block_size, block_size, std::nullopt), input_ts);
  ASSERT_EQ(get_aligned_tx_block_start(input_ts, 2 * block_size, block_size, std::nullopt), input_ts);
}

TEST(IioTxBlockAlignment, PartialBufferEndsWithInput)
{
  // A partial buffer (e.g., up to the next slot boundary) places the block so that it ends together with the input.
  ASSERT_EQ(get_aligned_tx_block_start(input_ts, nof_partial_samples, block_size, std::nullopt),
            input_ts + nof_partial_samples - block_size);
}

TEST(IioTxBlockAlignment, NeverBeforePreviousBlockEnd)
{
  // The previous block ends after the aligned start, so the new block starts where the previous one ends.
  constexpr baseband_gateway_timestamp late_previous_block_end = 98000;
  // The previous block ends before the aligned start, which is kept.
  constexpr baseband_gateway_timestamp early_previous_block_end = 90000;

  ASSERT_EQ(get_aligned_tx_block_start(input_ts, nof_partial_samples, block_size, late_previous_block_end),
            late_previous_block_end);
  ASSERT_EQ(get_aligned_tx_block_start(input_ts, nof_partial_samples, block_size, early_previous_block_end),
            input_ts + nof_partial_samples - block_size);
}

TEST(IioTxBlockAlignment, NoUnderflowNearZero)
{
  constexpr baseband_gateway_timestamp near_zero_ts = 100;
  ASSERT_EQ(get_aligned_tx_block_start(near_zero_ts, nof_partial_samples, block_size, std::nullopt), near_zero_ts);
}

TEST(IioTxBlockAlignment, FullBufferWithPreviousBlockEnd)
{
  // A full buffer starts the block at the input, both when it is contiguous with the previous block and after a gap.
  constexpr baseband_gateway_timestamp early_previous_block_end = 90000;

  ASSERT_EQ(get_aligned_tx_block_start(input_ts, block_size, block_size, input_ts), input_ts);
  ASSERT_EQ(get_aligned_tx_block_start(input_ts, block_size, block_size, early_previous_block_end), input_ts);
}

TEST(IioTxBlockAlignment, PreviousBlockEndAfterInput)
{
  // The previous block ends after the first input sample, so the new block starts where the previous one ends.
  constexpr baseband_gateway_timestamp previous_block_end = input_ts + 500;

  ASSERT_EQ(get_aligned_tx_block_start(input_ts, block_size, block_size, previous_block_end), previous_block_end);
  ASSERT_EQ(get_aligned_tx_block_start(input_ts, nof_partial_samples, block_size, previous_block_end),
            previous_block_end);
}

TEST(IioTimeline, ConvertsBetweenFpgaAndBasebandTime)
{
  iio_timeline timeline;
  ASSERT_EQ(timeline.to_baseband(input_ts), input_ts);
  ASSERT_EQ(timeline.to_fpga(input_ts), input_ts);

  // A receive block starting at FPGA time 7680 * 100 + 1234 starts on the baseband slot grid after the shift.
  constexpr baseband_gateway_timestamp first_block_ts = block_size * 100 + 1234;
  timeline.set_offset(first_block_ts % block_size);
  ASSERT_EQ(timeline.to_baseband(first_block_ts) % block_size, 0);
  ASSERT_EQ(timeline.to_fpga(timeline.to_baseband(first_block_ts)), first_block_ts);
}
