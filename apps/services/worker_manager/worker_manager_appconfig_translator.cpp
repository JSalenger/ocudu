// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "worker_manager_appconfig_translator.h"
#include "worker_manager_appconfig.h"
#include "worker_manager_config.h"

using namespace ocudu;

void ocudu::fill_worker_manager_main_pool_config(worker_manager_main_pool_config&  config,
                                                 const expert_execution_appconfig& exec_cfg)
{
  config.nof_threads     = exec_cfg.threads.main_pool.nof_threads;
  config.task_queue_size = exec_cfg.threads.main_pool.task_queue_size;
  config.backoff_period  = std::chrono::microseconds{exec_cfg.threads.main_pool.backoff_period};
  config.affinity_cfg    = exec_cfg.affinities.main_pool_cpu_cfg;
}
