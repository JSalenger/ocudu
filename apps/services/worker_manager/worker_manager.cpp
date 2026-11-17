// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "worker_manager.h"
#include "apps/helpers/executors/task_queue_sizes.h"
#include "ocudu/adt/byte_buffer.h"
#include "ocudu/adt/mpmc_queue.h"
#include "ocudu/support/executors/inline_task_executor.h"
#include "ocudu/support/executors/strand_executor.h"
#include "ocudu/support/timers.h"
#include <unordered_set>

using namespace ocudu;

namespace {

/// Observer that preinitializes the byte buffer pool and timers resources in each created thread.
class thread_resource_preinitializer final : public unique_thread::observer
{
public:
  explicit thread_resource_preinitializer(timer_manager& timers_) : timers(timers_) {}

  // See interface for documentation.
  void on_thread_creation() override
  {
    // Pre-initialize thread-local resources to avoid doing it in the critical path.
    init_byte_buffer_segment_pool_tls();
    // Pre-initialize timer queues to avoid doing it in the critical path.
    inline_task_executor dummy_executor;
    auto                 dummy_timer = timers.create_unique_timer(dummy_executor);
    dummy_timer.stop();
  }

  // See interface for documentation.
  void on_thread_destruction() override {}

private:
  timer_manager& timers;
};

} // namespace

worker_manager::worker_manager(const worker_manager_config& worker_cfg) :
  app_logger(ocudulog::fetch_basic_logger("ALL")),
  host_discovered_resources(discover_host_resources(worker_cfg.main_pool.affinity_cfg)),
  main_pool_affinity_mng({worker_cfg.main_pool.affinity_cfg})
{
  // Add preinitialization of resources to created threads.
  unique_thread::add_observer(std::make_unique<thread_resource_preinitializer>(*worker_cfg.app_timers));

  create_main_worker_pool(worker_cfg);
  create_support_strands();
  create_dedicated_workers(worker_cfg.requirements.dedicated_worker_requirements);
}

worker_manager::~worker_manager()
{
  stop();
}

void worker_manager::stop()
{
  if (running) {
    running = false;
    app_logger.info("Stopping workers...");
    exec_mng.stop();
    app_logger.info("Workers stopped successfully.");
  }
}

task_executor& worker_manager::get_executor(const std::string& queue_name) const
{
  const auto& executors = exec_mng.executors();
  const auto  it        = executors.find(queue_name);
  report_fatal_error_if_not(it != executors.end(), "Executor '{}' does not exist", queue_name);

  return *it->second;
}

/// Makes an estimation of the needed number of workers for the application's main thread pool.
static unsigned get_nof_main_pool_workers(const worker_manager_config& worker_cfg,
                                          const host_resources&        host_discovered_resources)
{
  // Number of CPUs left for the main pool workers after reserving the spare CPUs.
  unsigned nof_unreserved_cpus =
      std::max(host_discovered_resources.nof_available_cpus - host_discovered_resources.nof_spare_cpus, 1U);

  const os_sched_affinity_bitmask& main_pool_mask = host_discovered_resources.main_pool_mask;

  // Respect the configured number of main pool threads, if it was explicitly requested.
  if (worker_cfg.main_pool.nof_threads.has_value()) {
    unsigned nof_requested_workers = *worker_cfg.main_pool.nof_threads;

    // No manual thread pool configuration that over-provisions workers should reach the worker manager.
    ocudu_assert(
        nof_requested_workers <= host_discovered_resources.nof_available_cpus,
        "The number of requested main pool threads (i.e., {}) exceeds the number of available CPUs (i.e., {}).",
        nof_requested_workers,
        host_discovered_resources.nof_available_cpus);
    ocudu_assert(!main_pool_mask.any() || (main_pool_mask.count() >= nof_requested_workers),
                 "The number of requested main pool threads (i.e., {}) exceeds the number of CPUs in the main thread "
                 "pool affinity mask (i.e., {}).",
                 nof_requested_workers,
                 main_pool_mask.count());

    if (nof_requested_workers > nof_unreserved_cpus) {
      if (nof_requested_workers == host_discovered_resources.nof_available_cpus) {
        ocudulog::fetch_basic_logger("CONFIG").warning("The configured number of main pool threads (i.e., {}) uses all "
                                                       "available CPUs, leaving none for other tasks.",
                                                       nof_requested_workers);
      } else {
        ocudulog::fetch_basic_logger("CONFIG").warning("The configured number of main pool threads (i.e., {}) only "
                                                       "leaves {} of the {} available CPUs for other tasks.",
                                                       nof_requested_workers,
                                                       host_discovered_resources.nof_available_cpus -
                                                           nof_requested_workers,
                                                       host_discovered_resources.nof_available_cpus);
      }
    }

    return nof_requested_workers;
  }

  // Units contribute through the hint (e.g. DU low one per antenna, DU high one per cell).
  // The extra 2 workers are an application-level baseline that does not belong to any unit.
  unsigned nof_workers = worker_cfg.requirements.nof_main_pool_workers_hint + 2U;

  // If the main thread pool affinity mask is set, the user chose the CPUs of the main pool, so only cap the number of
  // workers to the number of CPUs in the mask.
  if (main_pool_mask.any()) {
    unsigned nof_mask_cpus = main_pool_mask.count();

    if (nof_workers > nof_mask_cpus) {
      ocudulog::fetch_basic_logger("CONFIG").warning(
          "Reducing the automatic number of main pool threads (i.e., {}) to the number of CPUs in the main thread pool "
          "affinity mask (i.e., {}).",
          nof_workers,
          nof_mask_cpus);
      return nof_mask_cpus;
    }

    return nof_workers;
  }

  // Otherwise, reserve the spare CPUs for other tasks.
  if (nof_workers > nof_unreserved_cpus) {
    ocudulog::fetch_basic_logger("CONFIG").warning("Reducing the automatic number of main pool threads from {} to {}, "
                                                   "as {} of the {} available CPUs are reserved for other tasks.",
                                                   nof_workers,
                                                   nof_unreserved_cpus,
                                                   host_discovered_resources.nof_spare_cpus,
                                                   host_discovered_resources.nof_available_cpus);
    return nof_unreserved_cpus;
  }

  return nof_workers;
}

/// Helper to calculate an upper bound on the number of preallocated producers for the main worker pool.
static unsigned get_nof_prealloc_producers(const worker_requirements& requirements, unsigned nof_workers_main_pool)
{
  // +2 accounts for the epoll broker and the main thread. Each dedicated worker can also push tasks to the main pool.
  return nof_workers_main_pool + 2 + requirements.dedicated_worker_requirements.size();
}

void worker_manager::create_main_worker_pool(const worker_manager_config& worker_cfg)
{
  using namespace execution_config_helper;

  // Configure main worker pool.
  nof_workers_general_pool        = get_nof_main_pool_workers(worker_cfg, host_discovered_resources);
  const auto     worker_pool_prio = os_thread_realtime_priority::max() - 2;
  const unsigned qsize            = worker_cfg.main_pool.task_queue_size;
  // Estimation of an upper bound on the number of implicit producers that are required.
  const unsigned nof_producers = get_nof_prealloc_producers(worker_cfg.requirements, nof_workers_general_pool);

  // Derive the CPU affinity mask of each worker according to the main pool pinning policy.
  std::vector<os_sched_affinity_bitmask> worker_masks;
  worker_masks.reserve(nof_workers_general_pool);
  for (unsigned i_worker = 0U; i_worker != nof_workers_general_pool; ++i_worker) {
    worker_masks.push_back(main_pool_affinity_mng.calcute_affinity_mask(sched_affinity_mask_types::main));
  }

  worker_pool main_pool{
      "main_pool",
      nof_workers_general_pool,
      // Used for upper PHY DL and MAC scheduling.
      {{"rt_prio_exec", concurrent_queue_policy::moodycamel_lockfree_bounded_mpmc, qsize, nof_producers},
       // Used for control plane and timer management.
       {"high_prio_exec", concurrent_queue_policy::moodycamel_lockfree_mpmc, qsize, nof_producers},
       // Used for PCAP writing and CU-UP.
       {"medium_prio_exec", concurrent_queue_policy::moodycamel_lockfree_mpmc, qsize, nof_producers},
       // Used for receiving data from external nodes.
       {"low_prio_exec", concurrent_queue_policy::moodycamel_lockfree_bounded_mpmc, qsize, nof_producers}},
      worker_cfg.main_pool.backoff_period,
      worker_pool_prio,
      std::move(worker_masks)};

  // Create main worker pool.
  if (!exec_mng.add_execution_context(create_execution_context(main_pool))) {
    report_fatal_error("Failed to instantiate {} execution context", main_pool.name);
  }

  non_rt_low_prio_exec    = exec_mng.executors().at("low_prio_exec");
  non_rt_medium_prio_exec = exec_mng.executors().at("medium_prio_exec");
  non_rt_hi_prio_exec     = exec_mng.executors().at("high_prio_exec");
  rt_hi_prio_exec         = exec_mng.executors().at("rt_prio_exec");

  ocudulog::fetch_basic_logger("CONFIG").info("Worker pool \"{}\" instantiated with #workers={}, "
                                              "task_queue_size={}, backoff_period={}us and priority={}.",
                                              main_pool.name,
                                              nof_workers_general_pool,
                                              qsize,
                                              worker_cfg.main_pool.backoff_period.count(),
                                              worker_pool_prio.native());
}

void worker_manager::create_support_strands()
{
  // Metrics strand configuration and instantiation.
  auto metric_strand =
      make_task_strand_ptr<concurrent_queue_policy::lockfree_mpmc>(non_rt_medium_prio_exec, default_task_queue_size);
  metrics_exec = metric_strand.get();
  executor_decorators_exec.push_back(std::move(metric_strand));

  // Timer source strand configuration and instantiation.
  auto timer_source_strand =
      make_task_strand_ptr<concurrent_queue_policy::lockfree_mpmc>(non_rt_hi_prio_exec, default_task_queue_size);
  timer_source_exec = timer_source_strand.get();
  executor_decorators_exec.push_back(std::move(timer_source_strand));
}

void worker_manager::create_dedicated_workers(span<const execution_config_helper::single_worker> workers)
{
  // Detect duplicated names before creating any thread, as each one would otherwise fail with a generic error.
  std::unordered_set<std::string> worker_names;
  std::unordered_set<std::string> exec_names;

  for (const auto& worker : workers) {
    report_fatal_error_if_not(
        worker_names.insert(worker.name).second, "Dedicated worker name '{}' is required more than once", worker.name);
    report_fatal_error_if_not(exec_names.insert(worker.queue.name).second &&
                                  exec_mng.executors().find(worker.queue.name) == exec_mng.executors().end(),
                              "Executor name '{}' of dedicated worker '{}' is already in use",
                              worker.queue.name,
                              worker.name);
  }

  for (const auto& worker : workers) {
    if (!exec_mng.add_execution_context(create_execution_context(worker))) {
      report_fatal_error("Failed to instantiate {} execution context", worker.name);
    }
  }
}

host_resources worker_manager::discover_host_resources(const os_sched_affinity_config& config)
{
  unsigned nof_available_cpus = cpu_architecture_info::get().get_host_nof_available_cpus();
  report_fatal_error_if_not(nof_available_cpus > 0, "Unable to derive the number of available CPUs");

  static constexpr auto max_nof_spare_cpus = 3U;

  return {.nof_available_cpus = nof_available_cpus,
          // Spare CPUs for other tasks, e.g. processing of packets by the kernel, RU timing, etc.
          .nof_spare_cpus = std::min(nof_available_cpus, max_nof_spare_cpus),
          .main_pool_mask = config.mask};
}
