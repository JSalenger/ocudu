// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "apps/services/worker_manager/worker_manager_appconfig.h"
#include "apps/services/worker_manager/worker_manager_appconfig_translator.h"
#include "apps/services/worker_manager/worker_manager_config.h"
#include "apps/units/application_unit.h"
#include "ocudu/adt/span.h"
#include <functional>

namespace ocudu {

/// Builds the worker manager configuration: main pool first, then the requirements of each unit, in the given order.
inline worker_manager_config
build_worker_manager_config(const expert_execution_appconfig&                    expert_cfg,
                            timer_manager*                                       app_timers,
                            executor_metrics_channel_registry*                   exec_metrics_channel_registry,
                            span<const std::reference_wrapper<application_unit>> units)
{
  worker_manager_config cfg;

  fill_worker_manager_main_pool_config(cfg.main_pool, expert_cfg);

  for (const auto& unit : units) {
    unit.get().fill_worker_manager_config(cfg);
  }

  cfg.app_timers                    = app_timers;
  cfg.exec_metrics_channel_registry = exec_metrics_channel_registry;

  return cfg;
}

} // namespace ocudu
