// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

/// \file
/// \brief Differential test of the LDPC rate matchers against each other and against a bit-by-bit reference of
/// TS38.212 Section 5.4.2.

#include "ldpc_graph_impl.h"
#include "ocudu/adt/bit_buffer.h"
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

static std::string describe(const codeblock_metadata& cfg, unsigned E, unsigned Z, const char* enc)
{
  return fmt::format("enc={} BG={} Z={} rv={} Qm={} E={} filler={} Nref={}",
                     enc,
                     cfg.tb_common.base_graph == ldpc_base_graph_type::BG1 ? 1 : 2,
                     Z,
                     cfg.tb_common.rv,
                     get_bits_per_symbol(cfg.tb_common.mod),
                     E,
                     cfg.cb_specific.nof_filler_bits,
                     cfg.tb_common.Nref);
}

/// Creates the rate matchers, other than the generic one, that the CPU supports.
static std::vector<std::pair<const char*, std::unique_ptr<ldpc_rate_matcher>>> create_optional_rate_matchers()
{
  std::vector<std::pair<const char*, std::unique_ptr<ldpc_rate_matcher>>> rate_matchers;
  for (const char* type : {"avx2", "gfni", "neon"}) {
    std::unique_ptr<ldpc_rate_matcher> rate_matcher = create_ldpc_rate_matcher_factory_sw(type)->create();
    if (rate_matcher) {
      rate_matchers.emplace_back(type, std::move(rate_matcher));
    }
  }
  return rate_matchers;
}

TEST(LdpcRateMatcherPacked, RandomAgainstGenericAndReference)
{
  std::mt19937 rgen(1234);

  static constexpr std::array<modulation_scheme, 6> mods = {modulation_scheme::BPSK,
                                                            modulation_scheme::QPSK,
                                                            modulation_scheme::QAM16,
                                                            modulation_scheme::QAM64,
                                                            modulation_scheme::QAM256,
                                                            modulation_scheme::QAM1024};

  // Encoders supported by the CPU.
  std::vector<std::pair<const char*, std::unique_ptr<ldpc_encoder>>> encoders;
  for (const char* type : {"generic", "avx2", "neon"}) {
    std::unique_ptr<ldpc_encoder> encoder = create_ldpc_encoder_factory_sw(type)->create();
    if (encoder) {
      encoders.emplace_back(type, std::move(encoder));
    }
  }

  // The other rate matchers are compared with the generic one.
  std::unique_ptr<ldpc_rate_matcher> rm_generic = create_ldpc_rate_matcher_factory_sw("generic")->create();
  ASSERT_TRUE(rm_generic);
  auto rm_others = create_optional_rate_matchers();

  dynamic_bit_buffer out_generic(MAX_CODEBLOCK_RM_SIZE);
  dynamic_bit_buffer out_other(MAX_CODEBLOCK_RM_SIZE);

  static constexpr unsigned nof_cases = 24000;
  unsigned                  nof_wraps = 0;
  for (unsigned i_case = 0; i_case != nof_cases; ++i_case) {
    // Code parameters.
    bool           bg1     = std::uniform_int_distribution<unsigned>(0, 1)(rgen) == 0;
    lifting_size_t ls      = all_lifting_sizes[std::uniform_int_distribution<unsigned>(0, NOF_LIFTING_SIZES - 1)(rgen)];
    unsigned       Z       = ls;
    unsigned       K       = (bg1 ? 22 : 10) * Z;
    unsigned       N       = (bg1 ? BG1_N_SHORT : BG2_N_SHORT) * Z;
    unsigned       nof_sys = K - 2 * Z;

    codeblock_metadata cfg     = {};
    cfg.tb_common.base_graph   = bg1 ? ldpc_base_graph_type::BG1 : ldpc_base_graph_type::BG2;
    cfg.tb_common.lifting_size = ls;
    cfg.tb_common.rv           = std::uniform_int_distribution<unsigned>(0, 3)(rgen);
    cfg.tb_common.mod          = mods[i_case % mods.size()];

    // No filler bits in a third of the cases.
    if (std::uniform_int_distribution<unsigned>(0, 2)(rgen) != 0) {
      unsigned max_filler             = std::min(nof_sys - 1, K / 2);
      cfg.cb_specific.nof_filler_bits = std::uniform_int_distribution<unsigned>(1, max_filler)(rgen);
    }

    // Circular buffer: full, limited above the systematic bits, or limited below the filler bits, as in small TBS_LBRM
    // configurations.
    unsigned filler_start = nof_sys - cfg.cb_specific.nof_filler_bits;
    switch (std::uniform_int_distribution<unsigned>(0, 4)(rgen)) {
      case 0:
        cfg.tb_common.Nref = 0;
        break;
      case 1:
        cfg.tb_common.Nref = N;
        break;
      case 2:
        cfg.tb_common.Nref = std::uniform_int_distribution<unsigned>(1, filler_start)(rgen);
        break;
      default:
        cfg.tb_common.Nref = std::uniform_int_distribution<unsigned>(K, N)(rgen);
        break;
    }
    cfg.cb_specific.full_length = N;

    // Rate-matched length: from tiny to several times the circular buffer, multiple of Qm.
    unsigned Qm               = get_bits_per_symbol(cfg.tb_common.mod);
    unsigned max_E            = std::min(MAX_CODEBLOCK_RM_SIZE, 4 * N);
    unsigned e_choice         = std::uniform_int_distribution<unsigned>(0, 3)(rgen);
    unsigned nof_sym          = (e_choice == 0) ? std::uniform_int_distribution<unsigned>(1, 64)(rgen)
                                                : std::uniform_int_distribution<unsigned>(1, max_E / Qm)(rgen);
    unsigned E                = nof_sym * Qm;
    cfg.cb_specific.rm_length = E;

    unsigned Ncb = (cfg.tb_common.Nref > 0) ? std::min(cfg.tb_common.Nref, N) : N;
    nof_wraps += (E > Ncb - cfg.cb_specific.nof_filler_bits) ? 1 : 0;

    // Random message with zero filler bits.
    dynamic_bit_buffer message(K);
    for (unsigned i = 0; i != K; ++i) {
      message.insert(static_cast<uint8_t>(rgen() & 1), i, 1);
    }
    for (unsigned i = K - cfg.cb_specific.nof_filler_bits; i != K; ++i) {
      message.insert(uint8_t(0), i, 1);
    }

    auto& [enc_name, encoder]           = encoders[i_case % encoders.size()];
    ldpc_encoder::configuration enc_cfg = {cfg.tb_common.base_graph, ls, cfg.tb_common.Nref};
    const ldpc_encoder_buffer&  cb      = encoder->encode(message, enc_cfg);

    out_generic.resize(E);
    out_other.resize(E);
    // Different initial contents, so that untouched bits are detected.
    ocuduvec::zero(out_generic.get_buffer());

    rm_generic->rate_match(out_generic, cb, cfg);

    std::vector<uint8_t> ref = reference_rate_match(cb, cfg, E);
    std::vector<uint8_t> got(E);
    ocuduvec::bit_unpack(got, out_generic);
    ASSERT_EQ(got, ref) << "generic vs reference: " << describe(cfg, E, Z, enc_name);

    for (auto& [rm_name, rm_other] : rm_others) {
      std::fill(out_other.get_buffer().begin(), out_other.get_buffer().end(), 0xa5);
      rm_other->rate_match(out_other, cb, cfg);
      ASSERT_EQ(out_other, out_generic) << rm_name << " vs generic: " << describe(cfg, E, Z, enc_name);
    }
  }
  // Make sure the circular buffer wrap-around is well covered.
  EXPECT_GT(nof_wraps, nof_cases / 10);
}

TEST(LdpcRateMatcherPacked, AllRemainders)
{
  std::mt19937 rgen(99);
  auto         factory = create_ldpc_encoder_factory_sw("generic");
  auto         encoder = factory->create();

  std::unique_ptr<ldpc_rate_matcher> rm_generic = create_ldpc_rate_matcher_factory_sw("generic")->create();
  ASSERT_TRUE(rm_generic);
  auto rm_others = create_optional_rate_matchers();
  if (rm_others.empty()) {
    GTEST_SKIP() << "The CPU does not support any other rate matcher.";
  }
  dynamic_bit_buffer out_generic(MAX_CODEBLOCK_RM_SIZE);
  dynamic_bit_buffer out_other(MAX_CODEBLOCK_RM_SIZE);

  for (modulation_scheme mod : {modulation_scheme::BPSK,
                                modulation_scheme::QPSK,
                                modulation_scheme::QAM16,
                                modulation_scheme::QAM64,
                                modulation_scheme::QAM256,
                                modulation_scheme::QAM1024}) {
    unsigned Qm = get_bits_per_symbol(mod);
    for (lifting_size_t ls : {LS2, LS15, LS104, LS384}) {
      unsigned           K = 22 * ls;
      dynamic_bit_buffer message(K);
      for (unsigned i = 0; i != K; ++i) {
        message.insert(static_cast<uint8_t>(rgen() & 1), i, 1);
      }
      const ldpc_encoder_buffer& cb = encoder->encode(message, {ldpc_base_graph_type::BG1, ls, 0});
      // Every number of symbols up to 300, which covers every remainder of the packed interleaver words and blocks.
      for (unsigned K_sym = 1; K_sym < 1100; K_sym += (K_sym < 300) ? 1 : 7) {
        unsigned           E        = K_sym * Qm;
        codeblock_metadata cfg      = {};
        cfg.tb_common.base_graph    = ldpc_base_graph_type::BG1;
        cfg.tb_common.lifting_size  = ls;
        cfg.tb_common.mod           = mod;
        cfg.tb_common.rv            = K_sym % 4;
        cfg.cb_specific.full_length = 66 * ls;
        cfg.cb_specific.rm_length   = E;
        out_generic.resize(E);
        out_other.resize(E);
        rm_generic->rate_match(out_generic, cb, cfg);
        for (auto& [rm_name, rm_other] : rm_others) {
          rm_other->rate_match(out_other, cb, cfg);
          ASSERT_EQ(out_other, out_generic)
              << fmt::format("{} vs generic: Qm={} Z={} E={}", rm_name, Qm, static_cast<unsigned>(ls), E);
        }
      }
    }
  }
}
