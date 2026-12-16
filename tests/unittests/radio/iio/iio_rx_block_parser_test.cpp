// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

/// \file
/// \brief Unit tests for the IIO receive block parser and the two-segment reads of the IIO alignment buffer.

#include "helpers/iio_alignment_buffer.h"
#include "helpers/iio_helper_functions.h"
#include "helpers/iio_rx_block_parser.h"
#include "iio_constants.h"
#include "ocudu/adt/to_array.h"
#include "ocudu/gateways/baseband/buffer/baseband_gateway_buffer_dynamic.h"
#include "gtest/gtest.h"
#include <vector>

using namespace ocudu;

/// Number of payload samples per packet used by the tests.
static constexpr unsigned nof_payload_samples = 24;
/// Number of samples per DMA block, including the header.
static constexpr unsigned block_size = nof_payload_samples + iio_header_length;
/// Timestamp of the first payload sample of the stream.
static constexpr baseband_gateway_timestamp initial_ts = 1000000;
/// Number of timestamp bits encoded by each component of a test sample.
static constexpr unsigned nof_sample_ts_bits = 14;
/// Mask selecting the timestamp bits encoded by each component of a test sample.
static constexpr baseband_gateway_timestamp sample_ts_mask = (1U << nof_sample_ts_bits) - 1;

/// \brief Returns a sample that encodes its timestamp.
///
/// Both components are positive, so a sample never matches a synchronization word.
static ci16_t make_sample(baseband_gateway_timestamp ts)
{
  return ci16_t(static_cast<int16_t>(ts & sample_ts_mask),
                static_cast<int16_t>((ts >> nof_sample_ts_bits) & sample_ts_mask));
}

/// Generates the FPGA sample stream: packets made of a header and the payload samples it timestamps.
static std::vector<ci16_t> make_stream(unsigned nof_packets)
{
  std::vector<ci16_t> stream(nof_packets * block_size);
  for (unsigned i_packet = 0; i_packet != nof_packets; ++i_packet) {
    span<ci16_t>               packet    = span<ci16_t>(stream).subspan(i_packet * block_size, block_size);
    baseband_gateway_timestamp packet_ts = initial_ts + i_packet * nof_payload_samples;
    write_iio_packet_header(packet.first(iio_header_length), packet_ts);
    for (unsigned i_sample = 0; i_sample != nof_payload_samples; ++i_sample) {
      packet[iio_header_length + i_sample] = make_sample(packet_ts + i_sample);
    }
  }
  return stream;
}

/// Concatenates the samples of a parsed block.
static std::vector<ci16_t> get_samples(const iio_rx_block_samples& samples)
{
  std::vector<ci16_t> result(samples.payload.first.begin(), samples.payload.first.end());
  result.insert(result.end(), samples.payload.second.begin(), samples.payload.second.end());
  return result;
}

/// Asserts that the parsed block samples are contiguous and start at the given timestamp.
static void assert_samples_from(const iio_rx_block_samples& samples, baseband_gateway_timestamp ts)
{
  std::vector<ci16_t> block_samples = get_samples(samples);
  ASSERT_EQ(block_samples.size(), nof_payload_samples);
  for (unsigned i_sample = 0; i_sample != nof_payload_samples; ++i_sample) {
    ASSERT_EQ(block_samples[i_sample], make_sample(ts + i_sample)) << "sample index " << i_sample;
  }
}

/// Asserts that the parsed block samples are contiguous and match their timestamp.
static void assert_timestamped(const iio_rx_block_samples& samples)
{
  ASSERT_TRUE(samples.timestamp.has_value());
  assert_samples_from(samples, *samples.timestamp);
}

/// Returns the timestamp encoded by the first sample of a parsed block.
static baseband_gateway_timestamp get_encoded_ts(const iio_rx_block_samples& samples)
{
  ci16_t sample = get_samples(samples).front();
  return static_cast<baseband_gateway_timestamp>(sample.real()) |
         (static_cast<baseband_gateway_timestamp>(sample.imag()) << nof_sample_ts_bits);
}

/// Corrupts the first synchronization word of the header of the given packet.
static void corrupt_header(span<ci16_t> stream, unsigned i_packet)
{
  stream[i_packet * block_size] = ci16_t(0, 0);
}

/// \brief Cuts the stream into blocks such that the header of each packet is at the given offset within a block.
///
/// The first block starts at sample <tt>(block_size - header_offset) % block_size</tt> of the stream.
static std::vector<span<ci16_t>> cut_blocks(span<ci16_t> stream, unsigned header_offset)
{
  std::vector<span<ci16_t>> blocks;
  for (unsigned start = (block_size - header_offset) % block_size; start + block_size <= stream.size();
       start += block_size) {
    blocks.push_back(stream.subspan(start, block_size));
  }
  return blocks;
}

namespace {

/// Fixture parameterized by a header offset that keeps the header within the block.
class iio_rx_block_parser_offset_test : public ::testing::TestWithParam<unsigned>
{};

} // namespace

TEST_P(iio_rx_block_parser_offset_test, HeaderWithinBlock)
{
  unsigned                  header_offset = GetParam();
  std::vector<ci16_t>       stream        = make_stream(8);
  std::vector<span<ci16_t>> blocks        = cut_blocks(stream, header_offset);
  iio_rx_block_parser       parser(nof_payload_samples);

  unsigned nof_realignments = 0;
  for (span<ci16_t> block : blocks) {
    iio_rx_block_samples samples = parser.parse(block);
    assert_timestamped(samples);
    nof_realignments += samples.realigned ? 1 : 0;
    ASSERT_EQ(parser.get_header_offset(), header_offset);
  }
  ASSERT_EQ(nof_realignments, (header_offset == 0) ? 0 : 1);
}

INSTANTIATE_TEST_SUITE_P(IioRxBlockParser,
                         iio_rx_block_parser_offset_test,
                         ::testing::Values(0, 1, 7, 8, 13, nof_payload_samples - 1, nof_payload_samples));

namespace {

/// Fixture parameterized by a header offset that makes the header straddle two blocks.
class iio_rx_block_parser_straddle_test : public ::testing::TestWithParam<unsigned>
{};

} // namespace

TEST_P(iio_rx_block_parser_straddle_test, HeaderStraddlingBlocks)
{
  unsigned                  header_offset = GetParam();
  std::vector<ci16_t>       stream        = make_stream(8);
  std::vector<span<ci16_t>> blocks        = cut_blocks(stream, header_offset);
  iio_rx_block_parser       parser(nof_payload_samples);

  // The first block only carries the beginning of the header that timestamps the next block samples.
  iio_rx_block_samples first = parser.parse(blocks.front());
  ASSERT_FALSE(first.timestamp.has_value());
  ASSERT_TRUE(first.realigned);
  ASSERT_EQ(get_samples(first).size(), nof_payload_samples);
  ASSERT_EQ(parser.get_header_offset(), header_offset);

  for (span<ci16_t> block : span<span<ci16_t>>(blocks).last(blocks.size() - 1)) {
    iio_rx_block_samples samples = parser.parse(block);
    assert_timestamped(samples);
    ASSERT_FALSE(samples.realigned);
  }
}

INSTANTIATE_TEST_SUITE_P(IioRxBlockParser,
                         iio_rx_block_parser_straddle_test,
                         ::testing::Values(nof_payload_samples + 1,
                                           nof_payload_samples + 3,
                                           nof_payload_samples + 6,
                                           nof_payload_samples + 7));

TEST(IioRxBlockParser, RealignsAfterDroppedSamples)
{
  std::vector<ci16_t> stream = make_stream(12);
  iio_rx_block_parser parser(nof_payload_samples);

  // Aligned blocks, then the FPGA drops some samples and the following blocks carry the header at another offset.
  constexpr unsigned nof_aligned_blocks = 3;
  constexpr unsigned nof_dropped        = 11;
  for (unsigned i_block = 0; i_block != nof_aligned_blocks; ++i_block) {
    assert_timestamped(parser.parse(span<ci16_t>(stream).subspan(i_block * block_size, block_size)));
  }

  std::optional<baseband_gateway_timestamp> previous_ts;
  unsigned                                  nof_realignments = 0;
  for (unsigned start = nof_aligned_blocks * block_size + nof_dropped; start + block_size <= stream.size();
       start += block_size) {
    iio_rx_block_samples samples = parser.parse(span<ci16_t>(stream).subspan(start, block_size));
    assert_timestamped(samples);
    nof_realignments += samples.realigned ? 1 : 0;
    if (previous_ts) {
      ASSERT_EQ(*samples.timestamp, *previous_ts + nof_payload_samples);
    }
    previous_ts = samples.timestamp;
  }
  ASSERT_EQ(parser.get_header_offset(), block_size - nof_dropped);
  ASSERT_EQ(nof_realignments, 1);
}

TEST(IioRxBlockParser, NoHeader)
{
  std::vector<ci16_t> block(block_size);
  for (unsigned i_sample = 0; i_sample != block_size; ++i_sample) {
    block[i_sample] = make_sample(i_sample);
  }
  iio_rx_block_parser parser(nof_payload_samples);

  iio_rx_block_samples samples = parser.parse(block);
  ASSERT_FALSE(samples.timestamp.has_value());
  ASSERT_FALSE(samples.realigned);
  ASSERT_EQ(samples.payload.first.data(), block.data() + iio_header_length);
  ASSERT_EQ(samples.payload.first.size(), nof_payload_samples);
  ASSERT_TRUE(samples.payload.second.empty());
}

namespace {

/// Fixture parameterized by the header offset of a stream with a corrupted header.
class iio_rx_block_parser_corrupted_header_test : public ::testing::TestWithParam<unsigned>
{};

} // namespace

TEST_P(iio_rx_block_parser_corrupted_header_test, KeepsLayoutOnCorruptedHeader)
{
  // A corrupted header while the stream is misaligned must not deliver the header samples as payload.
  unsigned            header_offset = GetParam();
  std::vector<ci16_t> stream        = make_stream(10);
  corrupt_header(stream, 5);
  std::vector<span<ci16_t>> blocks = cut_blocks(stream, header_offset);
  iio_rx_block_parser       parser(nof_payload_samples);

  std::optional<baseband_gateway_timestamp> expected_ts;
  unsigned                                  nof_missing_ts   = 0;
  unsigned                                  nof_realignments = 0;
  for (span<ci16_t> block : blocks) {
    iio_rx_block_samples samples = parser.parse(block);
    nof_realignments += samples.realigned ? 1 : 0;
    if (!expected_ts) {
      // Skip the blocks before the first timestamp, i.e., the first block of a header straddling two blocks.
      if (samples.timestamp) {
        assert_timestamped(samples);
        expected_ts = *samples.timestamp + nof_payload_samples;
      }
      continue;
    }

    // All the samples are delivered in order, with or without timestamp.
    assert_samples_from(samples, *expected_ts);
    if (samples.timestamp) {
      ASSERT_EQ(*samples.timestamp, *expected_ts);
    } else {
      ++nof_missing_ts;
    }
    *expected_ts += nof_payload_samples;
  }
  ASSERT_EQ(nof_missing_ts, 1);
  ASSERT_EQ(nof_realignments, 1);
  ASSERT_EQ(parser.get_header_offset(), header_offset);
}

INSTANTIATE_TEST_SUITE_P(IioRxBlockParser,
                         iio_rx_block_parser_corrupted_header_test,
                         ::testing::Values(7, nof_payload_samples, nof_payload_samples + 3));

namespace {

/// Fixture parameterized by the header offset of a stream with a lost block.
class iio_rx_block_parser_lost_block_test : public ::testing::TestWithParam<unsigned>
{};

} // namespace

TEST_P(iio_rx_block_parser_lost_block_test, TimestampInCurrentBlockSurvivesLostBlock)
{
  // When the header timestamp is entirely in the current block, a stale partial header does not affect it.
  unsigned                  header_offset = GetParam();
  std::vector<ci16_t>       stream        = make_stream(8);
  std::vector<span<ci16_t>> blocks        = cut_blocks(stream, header_offset);
  iio_rx_block_parser       parser(nof_payload_samples);

  parser.parse(blocks[0]);
  assert_timestamped(parser.parse(blocks[1]));
  // The third block is lost.
  iio_rx_block_samples samples = parser.parse(blocks[3]);
  assert_timestamped(samples);
  ASSERT_EQ(*samples.timestamp, get_encoded_ts(samples));
}

INSTANTIATE_TEST_SUITE_P(IioRxBlockParser,
                         iio_rx_block_parser_lost_block_test,
                         ::testing::Values(nof_payload_samples + 2, nof_payload_samples + 7));

TEST(IioRxBlockParser, StaleTimestampLsbAfterLostBlock)
{
  // At k = N + 1 the timestamp LSBs come from the saved partial header, which is stale after a lost block.
  std::vector<ci16_t>       stream = make_stream(8);
  std::vector<span<ci16_t>> blocks = cut_blocks(stream, nof_payload_samples + 1);
  iio_rx_block_parser       parser(nof_payload_samples);

  parser.parse(blocks[0]);
  assert_timestamped(parser.parse(blocks[1]));
  // The third block is lost: the next block is timestamped one block earlier than its samples.
  iio_rx_block_samples samples = parser.parse(blocks[3]);
  ASSERT_TRUE(samples.timestamp.has_value());
  ASSERT_FALSE(samples.realigned);
  ASSERT_EQ(get_encoded_ts(samples), initial_ts + 3 * nof_payload_samples);
  ASSERT_EQ(*samples.timestamp, initial_ts + 2 * nof_payload_samples);
  // The following header is assembled correctly.
  samples = parser.parse(blocks[4]);
  assert_timestamped(samples);
  ASSERT_EQ(*samples.timestamp, initial_ts + 4 * nof_payload_samples);
}

TEST(IioRxBlockParser, TransitionsBetweenInBlockAndStraddlingOffsets)
{
  std::vector<ci16_t> stream = make_stream(16);
  iio_rx_block_parser parser(nof_payload_samples);

  // Each drop of samples moves the header back by the number of dropped samples: 7 -> N + 3 -> 2.
  constexpr unsigned initial_offset   = 7;
  constexpr auto     drops            = to_array<unsigned>({0, 0, 0, 12, 0, 0, 0, 25, 0, 0, 0});
  unsigned           start            = block_size - initial_offset;
  unsigned           offset           = initial_offset;
  unsigned           nof_realignments = 0;
  for (unsigned drop : drops) {
    start += drop;
    offset = (offset + block_size - drop) % block_size;
    ASSERT_LE(start + block_size, stream.size());
    iio_rx_block_samples samples = parser.parse(span<ci16_t>(stream).subspan(start, block_size));
    nof_realignments += samples.realigned ? 1 : 0;
    ASSERT_EQ(get_samples(samples).size(), nof_payload_samples);
    ASSERT_EQ(parser.get_header_offset(), offset);
    // The blocks are timestamped, except the first one with a header straddling two blocks.
    bool first_straddling = (drop != 0) && (offset > nof_payload_samples);
    ASSERT_EQ(samples.timestamp.has_value(), !first_straddling);
    if (samples.timestamp) {
      assert_timestamped(samples);
    }
    start += block_size;
  }
  ASSERT_EQ(nof_realignments, 3);
}

TEST(IioRxBlockParser, StartSequence)
{
  // The stream start parses the first block alone and the next block is contiguous with it.
  constexpr unsigned        header_offset = 7;
  std::vector<ci16_t>       stream        = make_stream(4);
  std::vector<span<ci16_t>> blocks        = cut_blocks(stream, header_offset);
  iio_rx_block_parser       parser(nof_payload_samples);

  // The timestamp is the one of the first sample of the block, i.e., the header timestamp minus the header offset.
  iio_rx_block_samples first = parser.parse(blocks[0]);
  assert_timestamped(first);
  ASSERT_TRUE(first.realigned);
  // The first block holds the end of the first packet and the header of the second one.
  ASSERT_EQ(*first.timestamp, initial_ts + nof_payload_samples - header_offset);

  iio_rx_block_samples next = parser.parse(blocks[1]);
  assert_timestamped(next);
  ASSERT_FALSE(next.realigned);
  ASSERT_EQ(*next.timestamp, *first.timestamp + nof_payload_samples);
}

TEST(IioAlignmentBuffer, ReadsTwoSegments)
{
  std::vector<ci16_t> samples(nof_payload_samples);
  for (unsigned i_sample = 0; i_sample != nof_payload_samples; ++i_sample) {
    samples[i_sample] = make_sample(initial_ts + i_sample);
  }

  // Split the samples in two segments and read them back with an output size that crosses the segment boundary.
  constexpr unsigned   nof_first   = 10;
  constexpr unsigned   output_size = 7;
  constexpr unsigned   nof_ports   = 1;
  constexpr unsigned   i_port      = 0;
  iio_alignment_buffer buffer(nof_ports);
  buffer.load_block(iio_rx_block_view{.first  = span<ci16_t>(samples).first(nof_first),
                                      .second = span<ci16_t>(samples).last(nof_payload_samples - nof_first)},
                    initial_ts);

  std::vector<ci16_t>             result;
  baseband_gateway_buffer_dynamic output(nof_ports, output_size);
  while (!buffer.is_empty()) {
    ASSERT_EQ(buffer.get_current_ts(), initial_ts + result.size());
    unsigned           count        = buffer.read(output.get_writer());
    span<const ci16_t> read_samples = output.get_reader().get_channel_buffer(i_port).first(count);
    result.insert(result.end(), read_samples.begin(), read_samples.end());
  }
  ASSERT_EQ(result, samples);
}
