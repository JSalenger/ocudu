// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "helpers/iio_tx_block_alignment.h"
#include "gtest/gtest.h"

using namespace ocudu;

namespace {

constexpr unsigned block_size = 7680;

TEST(IioTxBlockAlignment, FullBufferStartsAtInput)
{
  ASSERT_EQ(get_aligned_tx_block_start(100000, block_size, block_size, std::nullopt), 100000);
  ASSERT_EQ(get_aligned_tx_block_start(100000, 2 * block_size, block_size, std::nullopt), 100000);
}

TEST(IioTxBlockAlignment, PartialBufferEndsWithInput)
{
  // A partial buffer (e.g., up to the next slot boundary) places the block so that it ends together with the input.
  ASSERT_EQ(get_aligned_tx_block_start(100000, 3000, block_size, std::nullopt), 100000 + 3000 - block_size);
}

TEST(IioTxBlockAlignment, NeverBeforePreviousBlockEnd)
{
  ASSERT_EQ(get_aligned_tx_block_start(100000, 3000, block_size, 98000), 98000);
  ASSERT_EQ(get_aligned_tx_block_start(100000, 3000, block_size, 90000), 100000 + 3000 - block_size);
}

TEST(IioTxBlockAlignment, NoUnderflowNearZero)
{
  ASSERT_EQ(get_aligned_tx_block_start(100, 3000, block_size, std::nullopt), 100);
}

TEST(IioTxBlockAlignment, FullBufferWithPreviousBlockEnd)
{
  // A full buffer starts the block at the input, both when it is contiguous with the previous block and after a gap.
  ASSERT_EQ(get_aligned_tx_block_start(100000, block_size, block_size, 100000), 100000);
  ASSERT_EQ(get_aligned_tx_block_start(100000, block_size, block_size, 90000), 100000);
}

TEST(IioTxBlockAlignment, PreviousBlockEndAfterInput)
{
  // The previous block ends after the first input sample, so the new block starts where the previous one ends.
  ASSERT_EQ(get_aligned_tx_block_start(100000, block_size, block_size, 100500), 100500);
  ASSERT_EQ(get_aligned_tx_block_start(100000, 3000, block_size, 100500), 100500);
}

} // namespace
