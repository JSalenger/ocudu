// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "du_high_config.h"
#include "ocudu/du/du_cell_config.h"
#include "ocudu/support/executors/task_executor.h"

namespace ocudu {

namespace odu {
class du_high_executor_mapper;
struct du_high_configuration;
} // namespace odu

class executor_metrics_channel_registry;
class worker_manager;
struct du_high_unit_config;
struct worker_manager_config;

/// Converts and returns the given gNB application configuration to a DU cell configuration.
std::vector<odu::du_cell_config> generate_du_cell_config(const du_high_unit_config& config);

/// Generates the DU high configuration from the given DU high unit configuration.
odu::du_high_configuration generate_du_high_config(const du_high_unit_config& du_high_unit_cfg);

/// Fills the DU high worker manager parameters of the given worker manager configuration.
void fill_du_high_worker_manager_config(worker_manager_config& config, const du_high_unit_config& unit_cfg);

/// \brief Creates the DU high executor mapper on top of the main pool of the given worker manager.
///
/// \param unit_cfg                      DU high unit configuration.
/// \param is_rt_mode_enabled            Set to true if the DU high runs in real-time mode (non blocking mode).
/// \param workers                       Worker manager.
/// \param exec_metrics_channel_registry Executor metrics channel registry, or nullptr to disable executor metrics.
std::unique_ptr<odu::du_high_executor_mapper>
create_du_high_unit_executor_mapper(const du_high_unit_config&         unit_cfg,
                                    bool                               is_rt_mode_enabled,
                                    worker_manager&                    workers,
                                    executor_metrics_channel_registry* exec_metrics_channel_registry);

/// Creates the strand that serializes the FAPI P5 control procedures and their response handlers.
std::unique_ptr<task_executor> create_fapi_ctrl_executor(worker_manager& workers);

} // namespace ocudu
