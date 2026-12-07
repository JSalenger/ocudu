// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

/// \file
/// \brief Benchmark of the LDPC rate matching processing paths.

#include "ldpc_graph_impl.h"
#include "ocudu/phy/upper/channel_coding/channel_coding_factories.h"
#include "ocudu/phy/upper/channel_coding/ldpc/ldpc_encoder.h"
#include "ocudu/support/benchmark_utils.h"
#include "ocudu/support/error_handling.h"
#include <getopt.h>
#include <random>
#include <string>
#include <vector>

using namespace ocudu;
using namespace ocudu::ldpc;

namespace {

/// Benchmark case.
struct benchmark_case {
  /// Case description.
  std::string description;
  /// Base graph.
  ldpc_base_graph_type base_graph;
  /// Lifting size.
  lifting_size_t lifting_size;
  /// Modulation scheme.
  modulation_scheme modulation;
  /// Rate-matched length.
  unsigned rm_length;
  /// Redundancy version.
  unsigned rv;
  /// Limited buffer rate matching length, zero for unlimited.
  unsigned Nref;
  /// Number of filler bits.
  unsigned nof_filler_bits;
};

} // namespace

static const std::vector<benchmark_case> benchmark_cases = {
    {"QPSK BG2 Z=384 R=0.10", ldpc_base_graph_type::BG2, LS384, modulation_scheme::QPSK, 38400, 0, 0, 0},
    {"QPSK BG2 Z=384 R=0.10 rv=2", ldpc_base_graph_type::BG2, LS384, modulation_scheme::QPSK, 38400, 2, 0, 0},
    {"QPSK BG1 Z=384 R=0.33", ldpc_base_graph_type::BG1, LS384, modulation_scheme::QPSK, 25344, 0, 0, 0},
    {"16QAM BG1 Z=384 R=0.53", ldpc_base_graph_type::BG1, LS384, modulation_scheme::QAM16, 16000, 0, 0, 0},
    {"64QAM BG1 Z=384 R=0.73", ldpc_base_graph_type::BG1, LS384, modulation_scheme::QAM64, 11568, 0, 0, 0},
    {"256QAM BG1 Z=384 R=0.93", ldpc_base_graph_type::BG1, LS384, modulation_scheme::QAM256, 9088, 0, 0, 0},
    {"256QAM BG1 Z=384 R=0.93 rv=3", ldpc_base_graph_type::BG1, LS384, modulation_scheme::QAM256, 9088, 3, 0, 0},
    {"1024QAM BG1 Z=384 R=0.93", ldpc_base_graph_type::BG1, LS384, modulation_scheme::QAM1024, 9090, 0, 0, 0},
    {"256QAM BG1 Z=52", ldpc_base_graph_type::BG1, LS52, modulation_scheme::QAM256, 1232, 0, 0, 0},
    {"QPSK BG2 Z=15", ldpc_base_graph_type::BG2, LS15, modulation_scheme::QPSK, 1500, 0, 0, 0},
    {"256QAM BG1 Z=384 Ncb=1462", ldpc_base_graph_type::BG1, LS384, modulation_scheme::QAM256, 8968, 0, 1462, 72},
    {"256QAM BG1 Z=384 Ncb=365", ldpc_base_graph_type::BG1, LS384, modulation_scheme::QAM256, 8960, 0, 365, 72},
    {"1024QAM BG1 Z=384 Ncb=1152", ldpc_base_graph_type::BG1, LS384, modulation_scheme::QAM1024, 8830, 0, 1152, 224},
};

static unsigned    nof_repetitions = 10000;
static std::string selected_type   = "all";
static bool        silent          = false;

static void usage(const char* prog)
{
  fmt::print("Usage: {} [-R repetitions] [-T type] [-s silent]\n", prog);
  fmt::print("\t-R Repetitions [Default {}]\n", nof_repetitions);
  fmt::print("\t-T Rate matcher type generic, avx2, gfni, neon or all [Default {}]\n", selected_type);
  fmt::print("\t-s Toggle silent operation [Default {}]\n", silent);
  fmt::print("\t-h Show this message\n");
}

static void parse_args(int argc, char** argv)
{
  int opt = 0;
  while ((opt = getopt(argc, argv, "R:T:sh")) != -1) {
    switch (opt) {
      case 'R':
        nof_repetitions = std::strtol(optarg, nullptr, 10);
        break;
      case 'T':
        selected_type = std::string(optarg);
        break;
      case 's':
        silent = (!silent);
        break;
      case 'h':
      default:
        usage(argv[0]);
        std::exit(0);
    }
  }
}

int main(int argc, char** argv)
{
  parse_args(argc, argv);

  // Rate matchers of the selected types that the CPU supports.
  std::vector<std::pair<std::string, std::unique_ptr<ldpc_rate_matcher>>> rate_matchers;
  for (const char* type : {"generic", "avx2", "gfni", "neon"}) {
    if ((selected_type == "all") || (selected_type == type)) {
      std::unique_ptr<ldpc_rate_matcher> rate_matcher = create_ldpc_rate_matcher_factory_sw(type)->create();
      if (rate_matcher) {
        rate_matchers.emplace_back(type, std::move(rate_matcher));
      }
    }
  }
  report_fatal_error_if_not(!rate_matchers.empty(), "No supported rate matcher of type {}.", selected_type);

  std::mt19937 rgen(0);

  std::unique_ptr<ldpc_encoder> encoder = create_ldpc_encoder_factory_sw("auto")->create();
  report_fatal_error_if_not(encoder, "Failed to create the LDPC encoder.");

  benchmarker        perf_meas("LDPC rate matcher", nof_repetitions);
  dynamic_bit_buffer output(MAX_CODEBLOCK_RM_SIZE);

  for (const benchmark_case& bench_case : benchmark_cases) {
    bool     is_bg1         = (bench_case.base_graph == ldpc_base_graph_type::BG1);
    unsigned message_length = (is_bg1 ? BG1_N_FULL - BG1_M : BG2_N_FULL - BG2_M) * bench_case.lifting_size;
    unsigned cb_length      = (is_bg1 ? BG1_N_SHORT : BG2_N_SHORT) * bench_case.lifting_size;

    // Random message with zero filler bits at the end.
    dynamic_bit_buffer message(message_length);
    for (unsigned i_bit = 0, i_end = message_length - bench_case.nof_filler_bits; i_bit != i_end; ++i_bit) {
      message.insert(static_cast<uint8_t>(rgen() & 1U), i_bit, 1);
    }
    for (unsigned i_bit = message_length - bench_case.nof_filler_bits; i_bit != message_length; ++i_bit) {
      message.insert(uint8_t(0), i_bit, 1);
    }
    const ldpc_encoder_buffer& codeblock =
        encoder->encode(message, {bench_case.base_graph, bench_case.lifting_size, bench_case.Nref});

    codeblock_metadata cfg          = {};
    cfg.tb_common.base_graph        = bench_case.base_graph;
    cfg.tb_common.lifting_size      = bench_case.lifting_size;
    cfg.tb_common.rv                = bench_case.rv;
    cfg.tb_common.mod               = bench_case.modulation;
    cfg.tb_common.Nref              = bench_case.Nref;
    cfg.cb_specific.nof_filler_bits = bench_case.nof_filler_bits;
    cfg.cb_specific.full_length     = cb_length;
    cfg.cb_specific.rm_length       = bench_case.rm_length;
    output.resize(bench_case.rm_length);

    for (auto& [type, rate_matcher_ptr] : rate_matchers) {
      // Lambdas cannot capture structured bindings in C++17.
      ldpc_rate_matcher& rate_matcher = *rate_matcher_ptr;
      perf_meas.new_measure(fmt::format("{:<32} {:<8}", bench_case.description, type),
                            bench_case.rm_length,
                            [&rate_matcher, &output, &codeblock, &cfg]() {
                              rate_matcher.rate_match(output, codeblock, cfg);
                              do_not_optimize(output.get_buffer().data());
                            });
    }
  }

  if (!silent) {
    perf_meas.print_percentiles_time();
    perf_meas.print_percentiles_throughput("bits");
  }
}
