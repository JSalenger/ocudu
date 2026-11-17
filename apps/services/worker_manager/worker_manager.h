// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "worker_manager_config.h"

namespace ocudu {

/// Host CPU resources available to the application.
struct host_resources {
  unsigned                  nof_available_cpus;
  unsigned                  nof_spare_cpus;
  os_sched_affinity_bitmask main_pool_mask;
};

/// Manages the workers of the application.
class worker_manager
{
public:
  explicit worker_manager(const worker_manager_config& config);
  ~worker_manager();

  /// Stops the worker manager.
  void stop();

  /// Returns the command line executor.
  task_executor& get_cmd_line_executor() const { return *non_rt_medium_prio_exec; }

  /// Returns the timer source executor.
  task_executor& get_timer_source_executor() const { return *timer_source_exec; }

  /// Returns the metrics executor.
  task_executor& get_metrics_executor() const { return *metrics_exec; }

  /// Returns the trace executor.
  task_executor& get_trace_executor() const { return *non_rt_low_prio_exec; }

  /// Executors of the main worker pool, by priority.
  struct main_pool_executors {
    task_executor& rt_hi_prio;
    task_executor& non_rt_hi_prio;
    task_executor& non_rt_medium_prio;
    task_executor& non_rt_low_prio;
    /// Number of workers of the main pool.
    unsigned nof_workers;
  };

  /// Returns the executors of the main worker pool.
  main_pool_executors get_main_pool_executors() const
  {
    return main_pool_executors{.rt_hi_prio         = *rt_hi_prio_exec,
                               .non_rt_hi_prio     = *non_rt_hi_prio_exec,
                               .non_rt_medium_prio = *non_rt_medium_prio_exec,
                               .non_rt_low_prio    = *non_rt_low_prio_exec,
                               .nof_workers        = nof_workers_general_pool};
  }

  /// Returns the executor of the dedicated worker with the given queue name.
  task_executor& get_executor(const std::string& queue_name) const;

private:
  /// Creates the main worker pool.
  void create_main_worker_pool(const worker_manager_config& worker_cfg);

  /// Creates the support strands.
  void create_support_strands();

  /// Creates a dedicated worker for each of the given worker requirements.
  void create_dedicated_workers(span<const execution_config_helper::single_worker> workers);

  /// Derives the host CPU resources available to the main worker pool.
  static host_resources discover_host_resources(const os_sched_affinity_config& config);

  ocudulog::basic_logger& app_logger;

  /// Instantiated raw executors.
  task_executor* non_rt_low_prio_exec    = nullptr;
  task_executor* non_rt_medium_prio_exec = nullptr;
  task_executor* non_rt_hi_prio_exec     = nullptr;
  task_executor* rt_hi_prio_exec         = nullptr;

  /// Serialized Executor used for metrics.
  task_executor* metrics_exec = nullptr;

  /// Serialized Executor used for timer ticking.
  task_executor* timer_source_exec = nullptr;

  /// Manager of execution contexts and respective executors instantiated by the application.
  task_execution_manager exec_mng;

  /// Collection of task executor decorators.
  std::vector<std::unique_ptr<task_executor>> executor_decorators_exec;

  /// Host discovered resources.
  host_resources host_discovered_resources;

  /// Affinity manager of the main pool workers, which applies the main pool pinning policy.
  os_sched_affinity_manager main_pool_affinity_mng;

  /// Total number of workers for the general task worker pool. Necessary for providing maximum concurrency level to
  /// the physical layer.
  unsigned nof_workers_general_pool = 0;

  /// State of worker_manager.
  bool running = true;
};

} // namespace ocudu
