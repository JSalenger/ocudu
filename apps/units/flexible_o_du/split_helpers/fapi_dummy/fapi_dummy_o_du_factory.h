// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "apps/units/flexible_o_du/o_du_unit.h"
#include "fapi_dummy_unit_config.h"
#include "ocudu/support/executors/task_executor.h"
#include <memory>
#include <vector>

namespace ocudu {

namespace odu {
class du_high_executor_mapper;
} // namespace odu

class executor_metrics_channel_registry;
class worker_manager;
struct o_du_high_unit_config;

/// Queue name of the FAPI dummy clock worker executor.
inline constexpr const char* fapi_dummy_exec_name = "fapi_dummy_exec";

/// Executors of the FAPI dummy.
struct fapi_dummy_executors {
  /// Executor that runs the slot clock loop.
  task_executor* clock_executor = nullptr;
  /// Sector executors, one per cell.
  std::vector<task_executor*> sector_executors;
  /// Storage of the sector strands, wrapped with metrics decorators if executor metrics are enabled.
  std::vector<std::unique_ptr<task_executor>> sector_storage;
};

/// \brief Creates the FAPI dummy executors on top of the workers required by the FAPI dummy.
///
/// \param nof_cells                     Number of cells, one sector executor is created per cell.
/// \param workers                       Worker manager.
/// \param exec_metrics_channel_registry Executor metrics channel registry, or nullptr to disable executor metrics.
fapi_dummy_executors create_fapi_dummy_executors(unsigned                           nof_cells,
                                                 worker_manager&                    workers,
                                                 executor_metrics_channel_registry* exec_metrics_channel_registry);

/// Creates an O-RAN DU whose O-DU high is connected to a FAPI dummy instead of a PHY and a Radio Unit.
o_du_unit create_fapi_dummy_o_du(const o_du_high_unit_config&  odu_high_cfg,
                                 const fapi_dummy_unit_config& fapi_dummy_cfg,
                                 odu::du_high_executor_mapper& du_high_exec_mapper,
                                 task_executor&                fapi_ctrl_exec,
                                 const fapi_dummy_executors&   executors,
                                 const o_du_unit_dependencies& dependencies);

} // namespace ocudu
