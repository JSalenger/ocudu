// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "split6_o_du_low_application_unit_impl.h"
#include "apps/helpers/executors/task_queue_sizes.h"
#include "apps/services/worker_manager/worker_manager.h"
#include "apps/units/flexible_o_du/o_du_low/du_low_config_translator.h"
#include "apps/units/flexible_o_du/o_du_low/du_low_config_yaml_writer.h"
#include "apps/units/flexible_o_du/split_7_2/helpers/ru_ofh_config_translator.h"
#include "apps/units/flexible_o_du/split_7_2/helpers/ru_ofh_config_yaml_writer.h"
#include "apps/units/flexible_o_du/split_7_2/helpers/ru_ofh_factories.h"
#include "apps/units/flexible_o_du/split_8/helpers/ru_sdr_config_translator.h"
#include "apps/units/flexible_o_du/split_8/helpers/ru_sdr_config_yaml_writer.h"
#include "apps/units/flexible_o_du/split_8/helpers/ru_sdr_factories.h"
#include "fapi_adaptor/phy_fapi_p5_sector_operation_request_adaptor.h"
#include "metrics/split6_flexible_o_du_low_metrics_builder.h"
#include "split6_constants.h"
#include "split6_flexible_o_du_low.h"
#include "split6_flexible_o_du_low_session_factory.h"
#include "split6_o_du_low_unit_cli11_schema.h"
#include "split6_o_du_low_unit_config_validator.h"
#include "split6_o_du_low_unit_logger_registrator.h"
#include "ocudu/adt/mpmc_queue.h"
#include "ocudu/support/executors/executor_decoration_factory.h"
#include "ocudu/support/executors/strand_executor.h"

using namespace ocudu;

/// Queue name of the split 6 dedicated worker executor.
static constexpr const char* split6_exec_name = "split6_exec";

/// Returns the requirement of the dedicated worker that processes the split 6 FAPI messages.
static execution_config_helper::single_worker make_split6_worker_requirement()
{
  return {.name            = "split6",
          .queue           = {split6_exec_name, concurrent_queue_policy::lockfree_mpmc, default_task_queue_size},
          .wait_sleep_time = std::chrono::microseconds{10},
          .prio            = os_thread_realtime_priority::max() - 1,
          .mask            = {}};
}

/// Returns true if the DU low must run in blocking mode, i.e. when the radio is ZMQ.
static bool is_blocking_mode_enabled(const split6_o_du_low_unit_config& config)
{
  const auto* ru_sdr = std::get_if<ru_sdr_unit_config>(&config.ru_cfg);
  return ru_sdr != nullptr && ru_sdr->device_driver == "zmq";
}

/// Derives the execution decisions of the split 6 O-DU low.
static o_du_execution_params generate_split6_execution_params(const split6_o_du_low_unit_config& config,
                                                              span<const du_low_cell_config>     cell_params)
{
  const auto* ru_sdr = std::get_if<ru_sdr_unit_config>(&config.ru_cfg);

  o_du_execution_params params{.is_blocking_mode = (ru_sdr != nullptr) && is_blocking_mode_enabled(config),
                               .du_low_concurrency =
                                   generate_du_low_concurrency_config(config.du_low_cfg, cell_params)};
  // The automatically derived PUSCH and SRS concurrency is based on placeholder cell parameters. Leave it unlimited
  // instead, unless the user sets a different value in the config.
  if (config.du_low_cfg.expert_execution_cfg.threads.max_pusch_and_srs_concurrency ==
      du_low_unit_expert_threads_config::concurrency_auto) {
    params.du_low_concurrency.max_pusch_and_srs_concurrency = du_low_unit_expert_threads_config::concurrency_unlimited;
  }

  return params;
}

/// \brief Returns the DU low cell parameters.
///
/// The cell parameters are unknown until a MAC requests the cell configuration, so they are placeholder values.
static std::vector<du_low_cell_config> generate_split6_du_low_cell_params()
{
  return std::vector<du_low_cell_config>(
      split6_du_low::NOF_CELLS_SUPPORTED,
      du_low_cell_config{.nof_dl_antennas      = split6_du_low::NOF_TX_ANTENNA_SUPPORTED,
                         .nof_ul_antennas      = split6_du_low::NOF_TX_ANTENNA_SUPPORTED,
                         .pusch_max_nof_layers = split6_du_low::PUSCH_MAX_NOF_LAYERS});
}

split6_o_du_low_application_unit_impl::split6_o_du_low_application_unit_impl(
    std::string_view                        app_name,
    std::unique_ptr<split6_o_du_low_plugin> plugin_) :
  plugin(std::move(plugin_))
{
  ocudu_assert(plugin, "Invalid split 6 O-DU low plugin");
}

void split6_o_du_low_application_unit_impl::on_loggers_registration()
{
  register_split6_o_du_low_loggers(unit_cfg);
  plugin->on_loggers_registration();
}

bool split6_o_du_low_application_unit_impl::are_metrics_enabled() const
{
  return unit_cfg.du_low_cfg.metrics_cfg.common_metrics_cfg.enabled();
}

void split6_o_du_low_application_unit_impl::on_configuration_parameters_autoderivation(CLI::App& app)
{
  autoderive_split6_o_du_low_parameters_after_parsing(app, unit_cfg);
  plugin->on_configuration_parameters_autoderivation(app);
}

bool split6_o_du_low_application_unit_impl::on_configuration_validation() const
{
  if (!plugin->on_configuration_validation()) {
    return false;
  }

  return validate_split6_o_du_low_unit_config(unit_cfg);
}

void split6_o_du_low_application_unit_impl::on_parsing_configuration_registration(CLI::App& app)
{
  configure_cli11_with_split6_o_du_low_unit_config_schema(app, unit_cfg);
  plugin->on_parsing_configuration_registration(app);
}

void split6_o_du_low_application_unit_impl::dump_config(YAML::Node& node) const
{
  fill_du_low_config_in_yaml_schema(node, unit_cfg.du_low_cfg);

  if (auto* ru_ofh = std::get_if<ru_ofh_unit_parsed_config>(&unit_cfg.ru_cfg)) {
    fill_ru_ofh_config_in_yaml_schema(node, ru_ofh->config);
  } else if (auto* ru_sdr = std::get_if<ru_sdr_unit_config>(&unit_cfg.ru_cfg)) {
    fill_ru_sdr_config_in_yaml_schema(node, *ru_sdr);
  }
}

void split6_o_du_low_application_unit_impl::fill_worker_manager_config(worker_manager_config& config)
{
  // Split 6 FAPI messages are handled in a dedicated worker, only if the plugin requires it.
  if (plugin->uses_dedicated_worker()) {
    config.requirements.dedicated_worker_requirements.push_back(make_split6_worker_requirement());
  }

  plugin->fill_worker_manager_config(config);

  const std::vector<du_low_cell_config> cell_params = generate_split6_du_low_cell_params();
  exec_params.emplace(generate_split6_execution_params(unit_cfg, cell_params));

  fill_du_low_worker_manager_config(config, exec_params->is_blocking_mode, cell_params);

  if (auto* ru_sdr = std::get_if<ru_sdr_unit_config>(&unit_cfg.ru_cfg)) {
    fill_sdr_worker_manager_config(config, *ru_sdr);
  } else if (auto* ru_ofh = std::get_if<ru_ofh_unit_parsed_config>(&unit_cfg.ru_cfg)) {
    fill_ofh_worker_manager_config(config, ru_ofh->config);
  }
}

void split6_o_du_low_application_unit_impl::create_executor_mappers(const executor_mapper_dependencies& dependencies)
{
  ocudu_assert(exec_params, "The worker manager configuration must be filled before creating the executor mappers");
  const bool is_blocking_mode = exec_params->is_blocking_mode;

  const worker_manager::main_pool_executors main_pool = dependencies.workers.get_main_pool_executors();

  // Split 6 FAPI executor: the dedicated split 6 worker if the plugin requires it, otherwise a strand on the main pool.
  task_executor* split6_base_exec = nullptr;
  if (plugin->uses_dedicated_worker()) {
    split6_base_exec = &dependencies.workers.get_executor(split6_exec_name);
  } else {
    split6_exec_storage = make_task_strand_ptr<concurrent_queue_policy::lockfree_mpmc>(main_pool.non_rt_medium_prio,
                                                                                       default_task_queue_size);
    split6_base_exec    = split6_exec_storage.get();
  }

  // Split 6 control executor, a strand on the main pool.
  split6_ctrl_exec = make_task_strand_ptr<concurrent_queue_policy::lockfree_mpmc>(main_pool.non_rt_medium_prio,
                                                                                  default_task_queue_size);

  if (dependencies.exec_metrics_channel_registry) {
    execution_decoration_config split6_cfg;
    split6_cfg.metrics.emplace("split6_exec", *dependencies.exec_metrics_channel_registry, false);
    split6_exec_decorator = decorate_executor(*split6_base_exec, split6_cfg);
    split6_exec           = split6_exec_decorator.get();

    execution_decoration_config ctrl_cfg;
    ctrl_cfg.metrics.emplace("split6_ctrl_exec", *dependencies.exec_metrics_channel_registry, false);
    split6_ctrl_exec = decorate_executor(std::move(split6_ctrl_exec), ctrl_cfg);
  } else {
    split6_exec = split6_base_exec;
  }

  du_low_exec_mapper = create_du_low_unit_executor_mapper(unit_cfg.du_low_cfg,
                                                          exec_params->du_low_concurrency,
                                                          exec_params->is_blocking_mode,
                                                          dependencies.workers,
                                                          dependencies.exec_metrics_channel_registry);

  if (const auto* ru_ofh = std::get_if<ru_ofh_unit_parsed_config>(&unit_cfg.ru_cfg)) {
    ofh_exec_mapper = create_ofh_executor_mapper(ru_ofh->config, dependencies.workers);
  } else if (const auto* ru_sdr = std::get_if<ru_sdr_unit_config>(&unit_cfg.ru_cfg)) {
    // In blocking mode, the lower PHY shares the DU low sequential executor.
    task_executor* sequential_exec = is_blocking_mode ? &get_du_low_sequential_executor(dependencies.workers) : nullptr;
    sdr_exec_mapper                = create_sdr_executor_mapper(
        *ru_sdr, sequential_exec, dependencies.workers, dependencies.exec_metrics_channel_registry);
  }
}

split6_o_du_low_unit split6_o_du_low_application_unit_impl::create_flexible_o_du_low(
    worker_manager&                              workers,
    app_services::metrics_channel_collection&    metrics_channels,
    app_services::remote_server_metrics_gateway* remote_metrics_gateway,
    timer_manager&                               timers,
    ocudulog::basic_logger&                      logger)
{
  ocudu_assert(du_low_exec_mapper && split6_exec && split6_ctrl_exec,
               "Executor mappers must be created before the O-DU low");

  split6_o_du_low_unit output;

  // :TODO: Cyclic prefix and subcarrier spacing are hardcoded.
  std::chrono::nanoseconds symbol_duration(static_cast<int64_t>(
      SUBFRAME_DURATION_MSEC * 1e6 /
      (get_nsymb_per_slot(cyclic_prefix::NORMAL) * get_nof_slots_per_subframe(subcarrier_spacing::kHz30))));

  // :TODO: 0 is hardcoded to the cell id. Difficult to add here the PCI as it is a parameter that will be readed
  // dynamically after the CONFIG.request FAPI message.
  auto* notifier = build_split6_flexible_o_du_low_metrics_config(metrics_channels,
                                                                 remote_metrics_gateway,
                                                                 unit_cfg.du_low_cfg.metrics_cfg.common_metrics_cfg,
                                                                 {0},
                                                                 symbol_duration);

  // Split 6 flexible O-DU low manager dependencies.
  split6_flexible_o_du_low_dependencies dependencies;
  dependencies.phy_p5_adaptor = std::make_unique<fapi_adaptor::phy_fapi_p5_sector_operation_request_adaptor>(logger);
  dependencies.mac_p5_adaptor = plugin->create_fapi_p5_sector_adaptor(
      dependencies.phy_p5_adaptor->get_p5_requests_gateway(), *split6_exec, *split6_ctrl_exec);
  dependencies.odu_low_session_factory = std::make_unique<split6_flexible_o_du_low_session_factory>(
      unit_cfg,
      workers,
      timers,
      notifier,
      plugin->create_fapi_p7_sector_adaptor_factory(*split6_exec, *split6_ctrl_exec),
      *du_low_exec_mapper,
      ofh_exec_mapper.get(),
      sdr_exec_mapper.get());

  auto odu_low = std::make_unique<split6_flexible_o_du_low>(std::move(dependencies));

  output.odu_low = std::move(odu_low);

  return output;
}

std::unique_ptr<split6_o_du_low_application_unit_impl>
ocudu::create_flexible_o_du_low_application_unit(std::string_view app_name)
{
  return std::make_unique<split6_o_du_low_application_unit_impl>(app_name, create_split6_o_du_low_plugin(app_name));
}
