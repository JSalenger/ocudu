// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "lib/scheduler/config/logical_channel_config_pool.h"
#include "lib/scheduler/ue_context/logical_channel_system.h"
#include "lib/scheduler/ue_context/ue_drx_controller.h"
#include "ocudu/ocudulog/ocudulog.h"
#include "ocudu/support/benchmark_utils.h"
#include <getopt.h>
#include <limits>

using namespace ocudu;

namespace {

struct bench_params {
  unsigned nof_repetitions = 10000;
  unsigned nof_ues         = 512;
};

} // namespace

static void usage(const char* prog, const bench_params& params)
{
  fmt::print("Usage: {} [-R repetitions] [-U UEs]\n", prog);
  fmt::print("\t-R Repetitions [Default {}]\n", params.nof_repetitions);
  fmt::print("\t-U Number of UEs, one serving cell each [Default {}]\n", params.nof_ues);
  fmt::print("\t-h Show this message\n");
}

// Parses a whole decimal number of at least min_value, or exits.
static unsigned parse_unsigned(const char* prog, const bench_params& params, const char* arg, long min_value)
{
  char*      end   = nullptr;
  const long value = std::strtol(arg, &end, 10);
  if (end == arg or *end != '\0' or value < min_value or value > std::numeric_limits<unsigned>::max()) {
    fmt::print("Invalid value \"{}\"\n", arg);
    usage(prog, params);
    std::exit(1);
  }
  return static_cast<unsigned>(value);
}

static void parse_args(int argc, char** argv, bench_params& params)
{
  int opt = 0;
  while ((opt = getopt(argc, argv, "R:U:h")) != -1) {
    switch (opt) {
      case 'R':
        params.nof_repetitions = parse_unsigned(argv[0], params, optarg, 1);
        break;
      case 'U':
        params.nof_ues = parse_unsigned(argv[0], params, optarg, 0);
        break;
      case 'h':
      default:
        usage(argv[0], params);
        std::exit(0);
    }
  }
}

int main(int argc, char** argv)
{
  bench_params params{};
  parse_args(argc, argv, params);

  ocudulog::fetch_basic_logger("SCHED").set_level(ocudulog::basic_levels::warning);
  ocudulog::init();

  const subcarrier_spacing      scs = subcarrier_spacing::kHz30;
  const drx_config              drx_cfg{std::chrono::milliseconds{80},
                           std::chrono::milliseconds{0},
                           std::chrono::milliseconds{10},
                           std::chrono::milliseconds{20},
                           8,
                           8};
  logical_channel_config_pool   cfg_pool;
  logical_channel_system        lc_ch_sys;
  ue_logical_channel_repository ue_lc_chs = lc_ch_sys.create_ue(to_du_ue_index(0), scs, cfg_pool.create({}));

  benchmarker bm(fmt::format("DRX work per slot, {} UEs", params.nof_ues), params.nof_repetitions);

  // The PUSCH of a grant comes k2 + K_offset slots after its PDCCH.
  const unsigned pusch_delay = 20;
  for (const unsigned grant_period : {0U, 20U, 4U, 1U}) {
    std::vector<ue_drx_controller> ues;
    ues.reserve(params.nof_ues);
    for (unsigned i = 0; i != params.nof_ues; ++i) {
      ues.emplace_back(scs,
                       std::chrono::milliseconds{64},
                       drx_cfg,
                       ue_lc_chs.view(),
                       std::nullopt,
                       ocudulog::fetch_basic_logger("SCHED"));
    }
    std::vector<ue_drx_retx_timers> cells(params.nof_ues);
    slot_point                      sl{to_numerology_value(scs), 0};

    // As the scheduler does in a slot: the DRX tick of every UE, a PDCCH check per UE, then the UL grants of the
    // slot, each of which starts the UL retransmission timer of one HARQ process. A process is granted again only
    // after its window ends, as per TS 38.214, Section 6.1, so the windows run.
    auto run_slot = [&]() {
      unsigned nof_enabled = 0;
      for (unsigned i = 0; i != params.nof_ues; ++i) {
        ues[i].slot_indication(sl, ues[i].expire_retx_timers(sl, cells[i]));
        nof_enabled += ues[i].is_pdcch_enabled() ? 1 : 0;
      }
      if (grant_period != 0) {
        for (unsigned i = 0; i != params.nof_ues; ++i) {
          if ((sl.count() + i) % grant_period == 0) {
            ues[i].on_new_ul_pdcch_alloc(
                sl, sl + pusch_delay, cells[i], to_harq_id(sl.count() % MAX_NOF_HARQS), ul_harq_mode::mode_a, true);
          }
        }
      }
      do_not_optimize(nof_enabled);
      ++sl;
    };

    // Past the first on-duration, so the UEs that get no grant are asleep.
    for (unsigned i = 0; i != 200; ++i) {
      run_slot();
    }
    bm.new_measure(grant_period == 0 ? std::string("no grants")
                                     : fmt::format("a UL grant every {} slots per UE", grant_period),
                   params.nof_ues,
                   run_slot);
  }

  bm.print_percentiles_time();
}
