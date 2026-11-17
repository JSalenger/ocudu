// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "dynamic_o_du_translators.h"
#include "apps/services/worker_manager/worker_manager_config.h"
#include "apps/units/flexible_o_du/o_du_high/o_du_high_unit_config_translators.h"
#include "apps/units/flexible_o_du/o_du_low/du_low_config_translator.h"
#include "apps/units/flexible_o_du/split_7_2/helpers/ru_ofh_config_translator.h"
#include "apps/units/flexible_o_du/split_8/helpers/ru_sdr_config_translator.h"
#include "apps/units/flexible_o_du/split_helpers/du_low_cell_params.h"
#include "apps/units/flexible_o_du/split_helpers/fapi_dummy/fapi_dummy_o_du_factory.h"
#include "dynamic_o_du_unit_config.h"

using namespace ocudu;

ru_dummy_configuration ocudu::generate_ru_dummy_config(const ru_dummy_unit_config&                      ru_cfg,
                                                       span<const flexible_o_du_ru_config::cell_config> du_cells,
                                                       unsigned max_processing_delay_slots)
{
  ru_dummy_configuration out_cfg;

  const flexible_o_du_ru_config::cell_config& cell = du_cells.front();

  // Fill configuration parameters.
  out_cfg.are_metrics_enabled        = ru_cfg.metrics_cfg.enable_ru_metrics;
  out_cfg.scs                        = cell.scs;
  out_cfg.nof_sectors                = du_cells.size();
  out_cfg.max_processing_delay_slots = max_processing_delay_slots;
  out_cfg.dl_processing_delay        = ru_cfg.dl_processing_delay;
  out_cfg.time_scaling               = ru_cfg.time_scaling;

  return out_cfg;
}

static void fill_dummy_worker_manager_config(worker_manager_config& config, const ru_dummy_unit_config& ru_cfg)
{
  // The dummy RU is unique per application, so it uses the affinity of the first cell.
  os_sched_affinity_manager first_cell_affinity_mng({ru_cfg.cell_affinities.front().ru_cpu_cfg});

  config.requirements.dedicated_worker_requirements.push_back(
      {.name            = "ru_dummy",
       .queue           = {ru_dummy_exec_name, concurrent_queue_policy::locking_mpsc, 4},
       .wait_sleep_time = std::nullopt,
       .prio            = os_thread_realtime_priority::max(),
       .mask            = first_cell_affinity_mng.calcute_affinity_mask(sched_affinity_mask_types::ru)});
}

static void fill_fapi_dummy_worker_manager_config(worker_manager_config&        config,
                                                  const o_du_high_unit_config&  odu_high_cfg,
                                                  const fapi_dummy_unit_config& fapi_dummy_cfg)
{
  fill_o_du_high_worker_manager_config(config, odu_high_cfg);

  // The clock loop occupies its worker until the FAPI dummy is destroyed.
  os_sched_affinity_manager clock_affinity_mng({fapi_dummy_cfg.clock_cpu_cfg});

  config.requirements.dedicated_worker_requirements.push_back(
      {.name            = "fapi_dummy",
       .queue           = {fapi_dummy_exec_name, concurrent_queue_policy::locking_mpsc, 4},
       .wait_sleep_time = std::nullopt,
       .prio            = os_thread_realtime_priority::max(),
       .mask            = clock_affinity_mng.calcute_affinity_mask(sched_affinity_mask_types::ru)});
}

o_du_execution_params ocudu::fill_dynamic_du_worker_manager_config(worker_manager_config&          config,
                                                                   const dynamic_o_du_unit_config& unit_cfg)
{
  if (const auto* fapi_dummy_cfg = std::get_if<fapi_dummy_unit_config>(&unit_cfg.odu_low_cfg)) {
    fill_fapi_dummy_worker_manager_config(config, unit_cfg.odu_high_cfg, *fapi_dummy_cfg);
    return o_du_execution_params{.is_blocking_mode = false};
  }

  const dynamic_o_du_low& odu_low                 = std::get<dynamic_o_du_low>(unit_cfg.odu_low_cfg);
  bool                    is_blocking_mode_enable = false;
  if (const auto* ru_sdr = std::get_if<ru_sdr_unit_config>(&odu_low.ru_cfg)) {
    is_blocking_mode_enable = (ru_sdr->device_driver == "zmq");
  }

  const auto*                           ru_sdr      = std::get_if<ru_sdr_unit_config>(&odu_low.ru_cfg);
  const std::vector<du_low_cell_config> cell_params = generate_du_low_cell_params(unit_cfg.odu_high_cfg);

  const o_du_execution_params params{.is_blocking_mode = (ru_sdr != nullptr) && is_blocking_mode_enable,
                                     .du_low_concurrency =
                                         generate_du_low_concurrency_config(odu_low.du_low_cfg, cell_params)};

  fill_o_du_high_worker_manager_config(config, unit_cfg.odu_high_cfg);
  fill_du_low_worker_manager_config(
      config, params.is_blocking_mode, generate_du_low_cell_params(unit_cfg.odu_high_cfg));

  if (ru_sdr) {
    fill_sdr_worker_manager_config(config, *ru_sdr);
  } else if (const auto* ru_ofh = std::get_if<ru_ofh_unit_parsed_config>(&odu_low.ru_cfg)) {
    fill_ofh_worker_manager_config(config, ru_ofh->config);
  } else if (const auto* ru_dummy = std::get_if<ru_dummy_unit_config>(&odu_low.ru_cfg)) {
    fill_dummy_worker_manager_config(config, *ru_dummy);
  }

  return params;
}
