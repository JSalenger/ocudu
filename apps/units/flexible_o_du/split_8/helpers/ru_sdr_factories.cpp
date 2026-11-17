// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "ru_sdr_factories.h"
#include "apps/services/worker_manager/worker_manager.h"
#include "apps/units/flexible_o_du/split_helpers/flexible_o_du_configs.h"
#include "ru_sdr_config_translator.h"
#include "ocudu/ru/sdr/ru_sdr_executor_mapper.h"
#include "ocudu/ru/sdr/ru_sdr_factory.h"
#include "ocudu/support/error_handling.h"

using namespace ocudu;

std::unique_ptr<radio_unit> ocudu::create_sdr_radio_unit(const ru_sdr_unit_config&            ru_sdr_cfg,
                                                         const flexible_o_du_ru_config&       du_ru_config,
                                                         const flexible_o_du_ru_dependencies& ru_dependencies,
                                                         ru_sdr_executor_mapper&              exec_mapper)
{
  ru_sdr_configuration config = generate_ru_sdr_config(
      ru_sdr_cfg, du_ru_config.cells, du_ru_config.max_processing_delay, du_ru_config.dft_processor_type);

  ru_sdr_dependencies deps = {
      .radio_exec      = exec_mapper.asynchronous_radio_executor(),
      .rf_logger       = ocudulog::fetch_basic_logger("RF"),
      .symbol_notifier = ru_dependencies.symbol_notifier,
      .timing_notifier = ru_dependencies.timing_notifier,
      .error_notifier  = ru_dependencies.error_notifier,
  };

  deps.sector_dependencies.reserve(config.lower_phy_config.size());
  for (unsigned i = 0, e = config.lower_phy_config.size(); i != e; ++i) {
    ru_sdr_sector_executor_mapper& sector_exec_map = exec_mapper[i];

    deps.sector_dependencies.emplace_back(
        ru_sdr_sector_dependencies{.logger                 = ocudulog::fetch_basic_logger("PHY"),
                                   .rx_task_executor       = sector_exec_map.receiver_executor(),
                                   .tx_task_executor       = sector_exec_map.transmitter_executor(),
                                   .dl_task_executor       = sector_exec_map.downlink_executor(),
                                   .ul_task_executor       = sector_exec_map.uplink_executor(),
                                   .ul_demod_task_executor = sector_exec_map.uplink_demodulation_executor(),
                                   .prach_async_executor   = sector_exec_map.prach_executor()});
  }

  return create_sdr_ru(config, deps);
}

std::unique_ptr<ru_sdr_executor_mapper>
ocudu::create_sdr_executor_mapper(const ru_sdr_unit_config&          ru_cfg,
                                  task_executor*                     sequential_exec,
                                  worker_manager&                    workers,
                                  executor_metrics_channel_registry* exec_metrics_channel_registry)
{
  report_fatal_error_if_not(sequential_exec, "The blocking lower PHY profile requires the DU low sequential executor");

  // One lower PHY executor set per cell, as fill_sdr_worker_manager_config() creates them.
  const unsigned nof_cells       = ru_cfg.expert_execution_cfg.cell_affinities.size();
  const bool     tracing_enabled = ru_cfg.tracer.executor_tracing_enable;
  task_executor& radio_exec      = workers.get_executor(sdr_radio_exec_name);
  task_executor& high_prio_exec  = workers.get_main_pool_executors().rt_hi_prio;

  switch (get_sdr_lower_phy_profile(ru_cfg)) {
    case lower_phy_thread_profile::blocking: {
      // The lower PHY runs sequentially on the DU low PHY worker.
      fmt::print("Lower PHY in executor sequential baseband mode.\n");
      return create_ru_sdr_executor_mapper(ru_sdr_executor_mapper_sequential_configuration{
          .asynchronous_exec             = &radio_exec,
          .common_exec                   = sequential_exec,
          .nof_sectors                   = nof_cells,
          .exec_metrics_channel_registry = exec_metrics_channel_registry,
          .executor_tracing_enable       = tracing_enabled});
    }
    case lower_phy_thread_profile::single: {
      ru_sdr_executor_mapper_single_configuration config{.radio_exec                    = &radio_exec,
                                                         .high_prio_executor            = &high_prio_exec,
                                                         .exec_metrics_channel_registry = exec_metrics_channel_registry,
                                                         .executor_tracing_enable       = tracing_enabled};
      config.baseband_exec.reserve(nof_cells);
      for (unsigned cell_id = 0; cell_id != nof_cells; ++cell_id) {
        config.baseband_exec.push_back(&workers.get_executor(get_sdr_lower_phy_exec_name("", cell_id)));
      }
      fmt::print("Lower PHY in single baseband executor mode.\n");
      return create_ru_sdr_executor_mapper(config);
    }
    case lower_phy_thread_profile::dual: {
      ru_sdr_executor_mapper_dual_configuration config{.radio_exec                    = &radio_exec,
                                                       .high_prio_executor            = &high_prio_exec,
                                                       .exec_metrics_channel_registry = exec_metrics_channel_registry,
                                                       .executor_tracing_enable       = tracing_enabled};
      config.baseband_exec.reserve(nof_cells);
      for (unsigned cell_id = 0; cell_id != nof_cells; ++cell_id) {
        config.baseband_exec.push_back({.tx_exec = &workers.get_executor(get_sdr_lower_phy_exec_name("_tx", cell_id)),
                                        .rx_exec = &workers.get_executor(get_sdr_lower_phy_exec_name("_rx", cell_id))});
      }
      fmt::print("Lower PHY in dual baseband executor mode.\n");
      return create_ru_sdr_executor_mapper(config);
    }
    case lower_phy_thread_profile::triple: {
      ru_sdr_executor_mapper_triple_configuration config{.radio_exec                    = &radio_exec,
                                                         .high_prio_executor            = &high_prio_exec,
                                                         .exec_metrics_channel_registry = exec_metrics_channel_registry,
                                                         .executor_tracing_enable       = tracing_enabled};
      config.baseband_exec.reserve(nof_cells);
      for (unsigned cell_id = 0; cell_id != nof_cells; ++cell_id) {
        config.baseband_exec.push_back({.tx_exec = &workers.get_executor(get_sdr_lower_phy_exec_name("_tx", cell_id)),
                                        .rx_exec = &workers.get_executor(get_sdr_lower_phy_exec_name("_rx", cell_id)),
                                        .ul_exec = &workers.get_executor(get_sdr_lower_phy_exec_name("_ul", cell_id))});
      }
      fmt::print("Lower PHY in triple executor mode.\n");
      return create_ru_sdr_executor_mapper(config);
    }
  }

  report_fatal_error("Invalid lower PHY thread profile");
}
