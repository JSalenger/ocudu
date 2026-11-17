// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "o_du_low_unit_factory_config.h"
#include "ocudu/adt/span.h"
#include "ocudu/du/du_low/o_du_low_config.h"
#include <memory>

namespace ocudu {

namespace odu {
class du_low_executor_mapper;
struct du_low_config;
} // namespace odu

class executor_metrics_channel_registry;
class worker_manager;
struct du_low_unit_config;
struct worker_manager_config;

/// \brief Returns the DU low sequential executor, where all the PHY tasks run in blocking mode.
///
/// Only available if fill_du_low_worker_manager_config() was called with blocking mode active.
task_executor& get_du_low_sequential_executor(worker_manager& workers);

/// Generates O-DU low configuration from the given parameters.
void generate_o_du_low_config(odu::o_du_low_config&                           out_config,
                              const du_low_unit_config&                       du_low_unit_cfg,
                              span<const o_du_low_unit_config::du_low_config> cells);

/// Per-cell parameters used by the DU low to auto-derive PUSCH/SRS concurrency.
struct du_low_cell_config {
  /// Number of downlink antenna ports.
  unsigned nof_dl_antennas = 1;
  /// Number of uplink antenna ports.
  unsigned nof_ul_antennas = 1;
  /// Channel bandwidth in MHz.
  unsigned channel_bw_mhz = 100;
  /// Maximum number of PUSCH transmission layers.
  unsigned pusch_max_nof_layers = 1;
  /// Ratio between the number of UL slots and the TDD period. Set to 1 for FDD, i.e. all slots are UL.
  double ul_ratio = 1.0;
};

/// Fills the DU low worker manager parameters of the given worker manager configuration.
void fill_du_low_worker_manager_config(worker_manager_config&         config,
                                       bool                           is_blocking_mode_active,
                                       span<const du_low_cell_config> cell_params);

/// Maximum concurrency of the DU low physical channels.
struct du_low_concurrency_config {
  /// Maximum PUCCH concurrency. Zero means unlimited.
  unsigned max_pucch_concurrency;
  /// Maximum joint PUSCH and SRS concurrency. Zero means unlimited.
  unsigned max_pusch_and_srs_concurrency;
  /// Maximum PDSCH concurrency. Zero means unlimited.
  unsigned max_pdsch_concurrency;
};

/// \brief Generates the DU low channel concurrency from the given configuration.
///
/// Derives the PUSCH and SRS concurrency from the cell parameters if it is set to automatic, and overrides the PDSCH
/// and PUSCH concurrency with the number of hardware-accelerated functions, if present.
du_low_concurrency_config generate_du_low_concurrency_config(const du_low_unit_config&      unit_cfg,
                                                             span<const du_low_cell_config> cell_params);

/// \brief Creates the DU low executor mapper on top of the workers required by fill_du_low_worker_manager_config().
///
/// \param unit_cfg                      DU low unit configuration.
/// \param concurrency                   DU low channel concurrency.
/// \param is_blocking_mode_active       Set to true if all the physical layer tasks run in the dedicated PHY worker.
/// \param workers                       Worker manager.
/// \param exec_metrics_channel_registry Executor metrics channel registry, or nullptr to disable executor metrics.
std::unique_ptr<odu::du_low_executor_mapper>
create_du_low_unit_executor_mapper(const du_low_unit_config&          unit_cfg,
                                   const du_low_concurrency_config&   concurrency,
                                   bool                               is_blocking_mode_active,
                                   worker_manager&                    workers,
                                   executor_metrics_channel_registry* exec_metrics_channel_registry);

} // namespace ocudu
