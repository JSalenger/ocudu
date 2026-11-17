// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "apps/units/flexible_o_du/split_helpers/flexible_o_du_configs.h"
#include "ocudu/ru/ofh/ru_ofh_configuration.h"
#include "ocudu/support/executors/unique_thread.h"

namespace ocudu {

struct ru_ofh_unit_config;
struct worker_manager_config;

/// Queue name of the Open Fronthaul timing worker executor.
inline constexpr const char* ofh_timing_exec_name = "ru_timing_exec";

/// Returns the queue name of the Open Fronthaul transmission and reception worker executor with the given index.
inline std::string get_ofh_txrx_exec_name(unsigned index)
{
  return "ru_txrx_exec_#" + std::to_string(index);
}

/// Converts and returns the given Open Fronthaul Radio Unit application unit configuration to a Open Fronthaul Radio
/// Unit configuration.
ru_ofh_configuration generate_ru_ofh_config(const ru_ofh_unit_config&                        ru_cfg,
                                            span<const flexible_o_du_ru_config::cell_config> cells,
                                            unsigned                                         max_processing_delay_slots,
                                            bool                                             uses_dpdk);

/// Fills the OFH worker manager parameters of the given worker manager configuration.
void fill_ofh_worker_manager_config(worker_manager_config& config, const ru_ofh_unit_config& ru_cfg);

/// Returns the CPU affinity of each Open Fronthaul transmission and reception worker.
std::vector<os_sched_affinity_bitmask> get_ofh_txrx_affinities(const ru_ofh_unit_config& ru_cfg);

} // namespace ocudu
