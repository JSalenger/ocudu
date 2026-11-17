// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "ru_ofh_factories.h"
#include "apps/services/worker_manager/worker_manager.h"
#include "apps/units/flexible_o_du/split_helpers/flexible_o_du_configs.h"
#include "ru_ofh_config_translator.h"
#include "ocudu/adt/format.h"
#include "ocudu/ru/ofh/ru_ofh_executor_mapper_factory.h"
#include "ocudu/ru/ofh/ru_ofh_factory.h"

using namespace ocudu;

std::unique_ptr<radio_unit> ocudu::create_ofh_radio_unit(const ru_ofh_unit_config&            ru_cfg,
                                                         const flexible_o_du_ru_config&       ru_config,
                                                         const flexible_o_du_ru_dependencies& ru_dependencies,
                                                         ru_ofh_executor_mapper&              exec_mapper,
                                                         bool                                 uses_dpdk)
{
  ru_ofh_dependencies dependencies;

  dependencies.logger             = &ocudulog::fetch_basic_logger("OFH");
  dependencies.rt_timing_executor = &exec_mapper.timing_executor();
  dependencies.timing_notifier    = &ru_dependencies.timing_notifier;
  dependencies.rx_symbol_notifier = &ru_dependencies.symbol_notifier;
  dependencies.error_notifier     = &ru_dependencies.error_notifier;

  // Configure sector.
  dependencies.sector_dependencies.reserve(ru_cfg.cells.size());
  for (unsigned i = 0, e = ru_cfg.cells.size(); i != e; ++i) {
    // The sector executor mapper provides the txrx, uplink and downlink executors.
    dependencies.sector_dependencies.emplace_back(
        ofh::sector_dependencies{.logger = dependencies.logger, .exec_mapper = exec_mapper[i]});
  }

  return create_ofh_ru(generate_ru_ofh_config(ru_cfg, ru_config.cells, ru_config.max_processing_delay, uses_dpdk),
                       std::move(dependencies));
}

std::unique_ptr<ru_ofh_executor_mapper> ocudu::create_ofh_executor_mapper(const ru_ofh_unit_config& ru_cfg,
                                                                          worker_manager&           workers)
{
  auto create_txrx_executors = [&workers, &ru_cfg]() {
    std::vector<task_executor*> txrx_executors;

    std::vector<os_sched_affinity_bitmask> ru_affinities = get_ofh_txrx_affinities(ru_cfg);
    txrx_executors.reserve(ru_affinities.size());

    for (unsigned i = 0, e = ru_affinities.size(); i != e; ++i) {
      txrx_executors.push_back(&workers.get_executor(get_ofh_txrx_exec_name(i)));
    }

    return txrx_executors;
  };

  auto create_dl_eaxc_per_sector = [&ru_cfg]() {
    // The mapper creates one serialization strand per downlink eAxC.
    std::vector<std::vector<unsigned>> dl_eaxc_per_sector;
    dl_eaxc_per_sector.reserve(ru_cfg.cells.size());

    for (const auto& cell : ru_cfg.cells) {
      dl_eaxc_per_sector.push_back(cell.ru_dl_port_id);
    }

    return dl_eaxc_per_sector;
  };

  const worker_manager::main_pool_executors main_pool = workers.get_main_pool_executors();

  return create_ofh_ru_executor_mapper(
      ru_ofh_executor_mapper_config{.dl_eaxc_per_sector = create_dl_eaxc_per_sector(),
                                    .downlink_executor  = &main_pool.rt_hi_prio,
                                    .uplink_executor    = &main_pool.rt_hi_prio,
                                    .txrx_executors     = create_txrx_executors(),
                                    .timing_executor    = &workers.get_executor(ofh_timing_exec_name)});
}
