// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Test of the packed LDPC rate matcher against a bit-by-bit reference of TS38.212 Section 5.4.2.

#include "compare_sequences.h"
#include "ldpc_graph_impl.h"
#include "ocudu/adt/bit_buffer.h"
#include "ocudu/adt/to_array.h"
#include "ocudu/ocuduvec/bit.h"
#include "ocudu/ocuduvec/zero.h"
#include "ocudu/phy/upper/channel_coding/channel_coding_factories.h"
#include "ocudu/phy/upper/channel_coding/ldpc/ldpc_encoder.h"
#include "ocudu/phy/upper/channel_coding/ldpc/ldpc_encoder_buffer.h"
#include <gtest/gtest.h>
#include <random>
#include <vector>

using namespace ocudu;
using namespace ocudu::ldpc;

/// Bit-by-bit reference of the rate matching, following TS38.212 Sections 5.4.2.1 and 5.4.2.2 literally.
static std::vector<uint8_t>
reference_rate_match(const ldpc_encoder_buffer& in, const codeblock_metadata& cfg, unsigned E)
{
  unsigned N   = in.get_codeblock_length();
  bool     bg1 = (N % BG1_N_SHORT) == 0;
  unsigned Z   = N / (bg1 ? BG1_N_SHORT : BG2_N_SHORT);
  unsigned Ncb = (cfg.tb_common.Nref > 0) ? std::min(cfg.tb_common.Nref, N) : N;

  static constexpr std::array<unsigned, 4> num_bg1 = {0, 17, 33, 56};
  static constexpr std::array<unsigned, 4> num_bg2 = {0, 13, 25, 43};
  unsigned                                 num     = bg1 ? num_bg1[cfg.tb_common.rv] : num_bg2[cfg.tb_common.rv];
  unsigned                                 den     = bg1 ? 66 : 50;
  unsigned                                 k0      = ((num * Ncb) / (den * Z)) * Z;

  // Filler bits sit at the end of the systematic part, which is (K_BG - 2) * Z bits long after puncturing.
  unsigned nof_sys      = ((bg1 ? 22U : 10U) - 2) * Z;
  unsigned filler_start = nof_sys - cfg.cb_specific.nof_filler_bits;

  dynamic_bit_buffer cb_packed(N);
  in.write_codeblock(cb_packed, 0);
  std::vector<uint8_t> cb(N);
  ocuduvec::bit_unpack(cb, cb_packed);

  std::vector<uint8_t> e(E);
  for (unsigned k = 0, j = 0; k != E; ++j) {
    unsigned idx = (k0 + j) % Ncb;
    if ((idx >= filler_start) && (idx < nof_sys)) {
      continue;
    }
    e[k++] = cb[idx];
  }

  unsigned             Qm = get_bits_per_symbol(cfg.tb_common.mod);
  std::vector<uint8_t> f(E);
  for (unsigned j = 0; j != E / Qm; ++j) {
    for (unsigned i = 0; i != Qm; ++i) {
      f[i + j * Qm] = e[i * (E / Qm) + j];
    }
  }
  return f;
}

/// Length of the circular buffer, relative to the codeblock.
enum class circular_buffer_length {
  /// The circular buffer is the whole codeblock.
  full,
  /// The circular buffer is shorter than the codeblock and longer than the systematic bits.
  above_systematic,
  /// The circular buffer ends before the filler bits, as in small TBS_LBRM configurations.
  below_filler,
};

/// Test parameters.
struct rate_matcher_test_parameters {
  ldpc_base_graph_type base_graph;
  lifting_size_t       lifting_size;
  unsigned             rv;
  modulation_scheme    modulation;
  unsigned             Nref;
  unsigned             nof_filler_bits;
  unsigned             nof_rate_matched_bits;
};

std::ostream& operator<<(std::ostream& os, const rate_matcher_test_parameters& tp)
{
  return os << fmt::format("BG{} LS{} RV{} {} Nref{} fill{} E{}",
                           fmt::underlying(tp.base_graph),
                           fmt::underlying(tp.lifting_size),
                           tp.rv,
                           to_string(tp.modulation),
                           tp.Nref,
                           tp.nof_filler_bits,
                           tp.nof_rate_matched_bits);
}

/// Returns the number of message bits, including the two punctured columns.
static unsigned get_message_length(ldpc_base_graph_type base_graph, lifting_size_t lifting_size)
{
  return ((base_graph == ldpc_base_graph_type::BG1) ? 22U : 10U) * lifting_size;
}

/// Returns the codeblock length after puncturing.
static unsigned get_codeblock_length(ldpc_base_graph_type base_graph, lifting_size_t lifting_size)
{
  return ((base_graph == ldpc_base_graph_type::BG1) ? BG1_N_SHORT : BG2_N_SHORT) * lifting_size;
}

/// Test fixture.
class LdpcRateMatcherPackedFixture : public ::testing::TestWithParam<rate_matcher_test_parameters>
{
protected:
  void SetUp() override
  {
    encoder = create_ldpc_encoder_factory_sw("generic")->create();
    ASSERT_TRUE(encoder);
    rate_matcher = create_ldpc_rate_matcher_factory_sw()->create();
    ASSERT_TRUE(rate_matcher);
  }

  /// Returns a random message of \c K bits whose last \c nof_filler_bits bits are zero.
  static dynamic_bit_buffer random_message(unsigned K, unsigned nof_filler_bits)
  {
    dynamic_bit_buffer message(K);
    for (unsigned i = 0; i != K; ++i) {
      message.insert(static_cast<uint8_t>(rgen() & 1), i, 1);
    }
    for (unsigned i = K - nof_filler_bits; i != K; ++i) {
      message.insert(uint8_t(0), i, 1);
    }
    return message;
  }

  static std::mt19937                rgen;
  std::unique_ptr<ldpc_encoder>      encoder;
  std::unique_ptr<ldpc_rate_matcher> rate_matcher;
};

std::mt19937 LdpcRateMatcherPackedFixture::rgen{1234};

TEST_P(LdpcRateMatcherPackedFixture, RateMatchAgainstReference)
{
  const rate_matcher_test_parameters& tp = GetParam();

  codeblock_metadata cfg          = {};
  cfg.tb_common.base_graph        = tp.base_graph;
  cfg.tb_common.lifting_size      = tp.lifting_size;
  cfg.tb_common.rv                = tp.rv;
  cfg.tb_common.mod               = tp.modulation;
  cfg.tb_common.Nref              = tp.Nref;
  cfg.cb_specific.full_length     = get_codeblock_length(tp.base_graph, tp.lifting_size);
  cfg.cb_specific.nof_filler_bits = tp.nof_filler_bits;
  cfg.cb_specific.rm_length       = tp.nof_rate_matched_bits;

  // Encode a random message.
  dynamic_bit_buffer message = random_message(get_message_length(tp.base_graph, tp.lifting_size), tp.nof_filler_bits);
  const ldpc_encoder_buffer& cb = encoder->encode(message, {tp.base_graph, tp.lifting_size, tp.Nref});

  // Rate match the codeblock. The output is zeroed so that the bits the rate matcher does not write are deterministic.
  dynamic_bit_buffer output(tp.nof_rate_matched_bits);
  ocuduvec::zero(output.get_buffer());
  rate_matcher->rate_match(output, cb, cfg);

  // Compare with the reference.
  std::vector<uint8_t> expected = reference_rate_match(cb, cfg, tp.nof_rate_matched_bits);
  std::vector<uint8_t> actual(tp.nof_rate_matched_bits);
  ocuduvec::bit_unpack(actual, output);
  error_type<std::string> result = compare_sequences(span<const uint8_t>(actual), span<const uint8_t>(expected));
  ASSERT_TRUE(result.has_value()) << result.error();
}

/// \brief Generates the test cases.
///
/// The base graph, lifting size, redundancy version, modulation and circular buffer length are combined exhaustively.
/// The selected bits wrap around the circular buffer in some of the BPSK and QPSK cases and never otherwise. The number
/// of filler bits, the value of Nref and the rate-matched length are random.
///
/// The packed interleaver reads the symbols 64 at a time, so its output also depends on the number of symbols modulo
/// 64. Extra cases cover every remainder for each modulation, after a random number of full words.
static std::vector<rate_matcher_test_parameters> generate_cases()
{
  static constexpr auto base_graphs =
      to_array<ldpc_base_graph_type>({ldpc_base_graph_type::BG1, ldpc_base_graph_type::BG2});

  // Smallest, odd, medium and largest lifting sizes.
  static constexpr auto lifting_sizes = to_array<lifting_size_t>({LS2, LS15, LS104, LS384});

  static constexpr auto redundancy_versions = to_array<unsigned>({0, 1, 2, 3});

  static constexpr auto modulations = to_array<modulation_scheme>({modulation_scheme::BPSK,
                                                                   modulation_scheme::QPSK,
                                                                   modulation_scheme::QAM16,
                                                                   modulation_scheme::QAM64,
                                                                   modulation_scheme::QAM256,
                                                                   modulation_scheme::QAM1024});

  static constexpr auto buffer_lengths = to_array<circular_buffer_length>(
      {circular_buffer_length::full, circular_buffer_length::above_systematic, circular_buffer_length::below_filler});

  std::mt19937 rgen(5678);

  // Draws a case with a random number of filler bits and a random Nref of the given circular buffer length. The
  // rate-matched length is left to the caller.
  auto draw_case = [&rgen](ldpc_base_graph_type   base_graph,
                           lifting_size_t         lifting_size,
                           unsigned               rv,
                           modulation_scheme      modulation,
                           circular_buffer_length buffer_length) {
    unsigned K       = get_message_length(base_graph, lifting_size);
    unsigned N       = get_codeblock_length(base_graph, lifting_size);
    unsigned nof_sys = K - 2 * lifting_size;

    rate_matcher_test_parameters tp = {base_graph, lifting_size, rv, modulation, 0, 0, 0};

    // No filler bits in a third of the cases.
    if (std::uniform_int_distribution<unsigned>(0, 2)(rgen) != 0) {
      tp.nof_filler_bits = std::uniform_int_distribution<unsigned>(1, std::min(nof_sys - 1, K / 2))(rgen);
    }

    switch (buffer_length) {
      case circular_buffer_length::full:
        tp.Nref = 0;
        break;
      case circular_buffer_length::above_systematic:
        tp.Nref = std::uniform_int_distribution<unsigned>(K, N)(rgen);
        break;
      case circular_buffer_length::below_filler:
        tp.Nref = std::uniform_int_distribution<unsigned>(1, nof_sys - tp.nof_filler_bits)(rgen);
        break;
    }
    return tp;
  };

  std::vector<rate_matcher_test_parameters> out;
  for (ldpc_base_graph_type base_graph : base_graphs) {
    for (lifting_size_t lifting_size : lifting_sizes) {
      for (unsigned rv : redundancy_versions) {
        for (modulation_scheme modulation : modulations) {
          for (circular_buffer_length buffer_length : buffer_lengths) {
            for (bool wrap : {false, true}) {
              // Only BPSK and QPSK wrap around the circular buffer.
              if (wrap && (modulation != modulation_scheme::BPSK) && (modulation != modulation_scheme::QPSK)) {
                continue;
              }

              rate_matcher_test_parameters tp = draw_case(base_graph, lifting_size, rv, modulation, buffer_length);

              // Number of bits read from the circular buffer before it wraps around, that is, without filler bits.
              unsigned N       = get_codeblock_length(base_graph, lifting_size);
              unsigned nof_sys = get_message_length(base_graph, lifting_size) - 2 * lifting_size;
              unsigned Ncb     = (tp.Nref > 0) ? std::min(tp.Nref, N) : N;
              unsigned period  = Ncb - ((Ncb >= nof_sys) ? tp.nof_filler_bits : 0);

              // The selected bits wrap around when the rate-matched length exceeds the period.
              unsigned Qm                 = get_bits_per_symbol(modulation);
              unsigned max_nof_symbols    = std::min(MAX_CODEBLOCK_RM_SIZE, 4 * N) / Qm;
              unsigned period_nof_symbols = period / Qm;
              if (!wrap && (period_nof_symbols == 0)) {
                continue;
              }
              unsigned min_symbols     = wrap ? period_nof_symbols + 1 : 1;
              unsigned max_symbols     = wrap ? max_nof_symbols : period_nof_symbols;
              tp.nof_rate_matched_bits = std::uniform_int_distribution<unsigned>(min_symbols, max_symbols)(rgen) * Qm;

              out.push_back(tp);
            }
          }
        }
      }
    }
  }

  // Every remainder of the 64-symbol interleaver words, after zero to four full words.
  std::uniform_int_distribution<unsigned> nof_words_dist(0, 4);
  for (modulation_scheme modulation : modulations) {
    for (unsigned remainder = 1; remainder <= 64; ++remainder) {
      rate_matcher_test_parameters tp          = draw_case(ldpc_base_graph_type::BG1,
                                                  lifting_sizes[remainder % lifting_sizes.size()],
                                                  (remainder / lifting_sizes.size()) % redundancy_versions.size(),
                                                  modulation,
                                                  circular_buffer_length::full);
      unsigned                     nof_symbols = 64 * nof_words_dist(rgen) + remainder;
      tp.nof_rate_matched_bits                 = nof_symbols * get_bits_per_symbol(modulation);
      out.push_back(tp);
    }
  }

  return out;
}

INSTANTIATE_TEST_SUITE_P(LdpcRateMatcherPacked, LdpcRateMatcherPackedFixture, ::testing::ValuesIn(generate_cases()));
