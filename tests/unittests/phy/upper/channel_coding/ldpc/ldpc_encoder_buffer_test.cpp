// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Unit test of the packed read of the LDPC encoder buffer against the unpacked read.

#include "ocudu/adt/bit_buffer.h"
#include "ocudu/ocuduvec/bit.h"
#include "ocudu/phy/upper/channel_coding/channel_coding_factories.h"
#include "ocudu/phy/upper/channel_coding/ldpc/ldpc_encoder.h"
#include "ocudu/phy/upper/channel_coding/ldpc/ldpc_encoder_buffer.h"
#include <gtest/gtest.h>
#include <random>

using namespace ocudu;
using namespace ocudu::ldpc;

namespace {

class LdpcEncoderBufferFixture : public ::testing::TestWithParam<std::string>
{};

TEST_P(LdpcEncoderBufferFixture, PackedReadMatchesUnpackedRead)
{
  std::unique_ptr<ldpc_encoder> encoder = create_ldpc_encoder_factory_sw(GetParam())->create();
  if (!encoder) {
    GTEST_SKIP() << "Encoder type " << GetParam() << " is not supported by this CPU.";
  }

  std::mt19937 rgen(1234);
  for (unsigned i_case = 0; i_case != 2000; ++i_case) {
    bool           is_bg1 = (i_case % 2) == 0;
    lifting_size_t ls     = all_lifting_sizes[std::uniform_int_distribution<unsigned>(0, NOF_LIFTING_SIZES - 1)(rgen)];
    unsigned       message_length = (is_bg1 ? 22 : 10) * static_cast<unsigned>(ls);

    dynamic_bit_buffer message(message_length);
    for (uint8_t& byte : message.get_buffer()) {
      byte = rgen() & 0xff;
    }
    ldpc_encoder::configuration cfg = {is_bg1 ? ldpc_base_graph_type::BG1 : ldpc_base_graph_type::BG2, ls, 0};
    const ldpc_encoder_buffer&  cb  = encoder->encode(message, cfg);

    unsigned           cb_length = cb.get_codeblock_length();
    dynamic_bit_buffer packed(cb_length);
    cb.write_codeblock(packed, 0);
    std::vector<uint8_t> unpacked(cb_length);
    ocuduvec::bit_unpack(unpacked, packed);

    unsigned offset = std::uniform_int_distribution<unsigned>(0, cb_length)(rgen);
    unsigned count  = std::uniform_int_distribution<unsigned>(0, cb_length - offset)(rgen);

    dynamic_bit_buffer out(count);
    for (uint8_t& byte : out.get_buffer()) {
      byte = rgen() & 0xff;
    }
    dynamic_bit_buffer expected(count);
    ocuduvec::bit_pack(expected, span<const uint8_t>(unpacked).subspan(offset, count));

    cb.write_codeblock(out, offset);

    ASSERT_EQ(out, expected) << fmt::format(
        "type={} BG={} Z={} offset={} count={}", GetParam(), is_bg1 ? 1 : 2, static_cast<unsigned>(ls), offset, count);
  }
}

INSTANTIATE_TEST_SUITE_P(LdpcEncoderBufferTest, LdpcEncoderBufferFixture, ::testing::Values("generic", "avx2", "neon"));

} // namespace
