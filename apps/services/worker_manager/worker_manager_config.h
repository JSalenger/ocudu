// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "apps/helpers/pcap/pcap_executor_mapper_config.h"
#include "os_sched_affinity_manager.h"
#include "ocudu/support/executors/task_execution_manager.h"

namespace ocudu {

class timer_manager;
class executor_metrics_channel_registry;

/// \brief Configuration of the application main worker pool.
///
/// Comes from the application expert execution configuration (main_pool section of the app configuration).
struct worker_manager_main_pool_config {
  /// Size, in number of threads, of the main thread pool. If not set, it is derived from the units requests.
  std::optional<unsigned> nof_threads;
  /// Main thread pool task queue size.
  unsigned task_queue_size;
  /// Main thread pool back-off period, in microseconds, when the task queue is empty.
  std::chrono::microseconds backoff_period{50};
  /// Main thread pool CPU affinity configuration.
  os_sched_affinity_config affinity_cfg;
};

/// \brief Execution resources required by the application.
///
/// Filled through application_unit::fill_worker_manager_config(). It does not identify who required what: the worker
/// manager builds the worker topology from these requirements without knowing which units or layers exist.
struct worker_requirements {
  /// \brief Number of main pool workers expected to be kept busy.
  ///
  /// Only used to derive the main pool size when worker_manager_main_pool_config::nof_threads is not set. E.g. DU low
  /// adds one per antenna and DU high one per cell.
  unsigned nof_main_pool_workers_hint = 0;
  /// \brief Requirements of the dedicated workers (threads outside the main pool).
  ///
  /// The worker manager creates and owns all the dedicated workers. Once created, their executors are retrieved by
  /// queue name.
  std::vector<execution_config_helper::single_worker> dedicated_worker_requirements;
};

/// Worker manager configuration.
struct worker_manager_config {
  /// RU OFH worker configuration.
  struct ru_ofh_config {
    /// Number of cells.
    unsigned nof_cells;
    /// RU timing CPU affinity mask.
    os_sched_affinity_bitmask ru_timing_cpu;
    /// Vector of affinities for the txrx workers.
    std::vector<os_sched_affinity_bitmask> txrx_affinities;
    /// Downlink eAxC (RU DL port) identifiers configured for each cell.
    std::vector<std::vector<unsigned>> dl_eaxc_per_sector;
  };

  /// RU SDR worker configuration.
  struct ru_sdr_config {
    /// Lower physical layer thread profiles.
    enum class lower_phy_thread_profile {
      /// Sequential mode - it guarantees that the entire physical layer operates in sequential mode using a single
      /// executor. This mode might not satisfy with real-time timings.
      sequential = 0,
      /// Single task worker for all the baseband processing.
      single,
      /// Two task workers - one for baseband reception and another for baseband transmission.
      dual,
      /// Dedicated task workers for each of the subtasks (transmission, reception and demodulation).
      triple
    };

    lower_phy_thread_profile profile;
    unsigned                 nof_cells;
    /// Enable task tracing.
    bool executor_tracing_enable = false;
  };

  /// RU dummy worker configuration.
  struct ru_dummy_config {};

  /// FAPI dummy worker configuration.
  struct fapi_dummy_config {
    /// Number of cells.
    unsigned nof_cells;
  };

  /// DU low worker configuration.
  struct du_low_config {
    bool     is_sequential_mode_active;
    unsigned max_pucch_concurrency;
    unsigned max_pusch_and_srs_concurrency;
    unsigned max_pdsch_concurrency;
    /// Number of downlink antennas indexed by cell. The vector size must match the number of cells.
    std::vector<unsigned> cell_nof_dl_antennas;
    /// Number of uplink antennas indexed by cell. The vector size must match the number of cells.
    std::vector<unsigned> cell_nof_ul_antennas;
    /// Whether to enable task tracing.
    bool executor_tracing_enable;
  };

  /// DU high executor configuration.
  struct du_high_config {
    /// DU-high UE data related tasks queue size.
    unsigned ue_data_tasks_queue_size;
    /// DU high number of cells.
    unsigned nof_cells;
    /// Real-time mode enabled flag.
    bool is_rt_mode_enabled;
    /// Whether to enable task tracing.
    bool executor_tracing_enable;
  };

  /// CU-UP executor configuration
  struct cu_up_config {
    unsigned max_nof_ue_strands = 16;
    /// UE task queue size.
    uint32_t dl_ue_executor_queue_size   = 2048;
    uint32_t ul_ue_executor_queue_size   = 2048;
    uint32_t ctrl_ue_executor_queue_size = 2048;
    /// Maximum batch size used in CU-UP strands.
    unsigned strand_batch_size = 256;
    /// Wether to offload socket TX to a dedicated strand.
    bool dedicated_io_ul_strand = true;
    /// Whether to enable task tracing.
    bool executor_tracing_enable = false;
    /// Whether to skip CU-UP executors when executors logging is enabled application wide.
    bool skip_cu_up_executor = true;
  };

  /// CU-CP executor configuration.
  struct cu_cp_config {};
  /// PCAP configuration.
  pcap_executor_mapper_config pcap_cfg;
  /// Main thread pool configuration.
  worker_manager_main_pool_config main_pool;
  /// Execution resources required by the application.
  worker_requirements requirements;
  /// Timer config.
  timer_manager* app_timers = nullptr;
  /// Vector of affinities mask indexed by cell.
  std::vector<std::vector<os_sched_affinity_config>> config_affinities;
  /// Split 6 enabled flag.
  bool is_split6_enabled = false;
  /// CU-UP configuration.
  std::optional<cu_up_config> cu_up_cfg;
  /// CU-CP configuration.
  std::optional<cu_cp_config> cu_cp_cfg;
  /// DU high configuration.
  std::optional<du_high_config> du_hi_cfg;
  /// DU low configuration
  std::optional<du_low_config> du_low_cfg;
  /// RU SDR configuration.
  std::optional<ru_sdr_config> ru_sdr_cfg;
  /// RU OFH configuration.
  std::optional<ru_ofh_config> ru_ofh_cfg;
  /// RU dummy configuration.
  std::optional<ru_dummy_config> ru_dummy_cfg;
  /// FAPI dummy configuration.
  std::optional<fapi_dummy_config> fapi_dummy_cfg;
  /// Executor metrics channel registry.
  executor_metrics_channel_registry* exec_metrics_channel_registry;
};

} // namespace ocudu
