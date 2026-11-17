// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "split_8_o_du_application_unit_impl.h"
#include "apps/units/flexible_o_du/o_du_high/o_du_high_unit_config_translators.h"
#include "apps/units/flexible_o_du/o_du_high/o_du_high_unit_pcap_factory.h"
#include "apps/units/flexible_o_du/o_du_low/du_low_config_translator.h"
#include "apps/units/flexible_o_du/split_8/helpers/ru_sdr_config_translator.h"
#include "apps/units/flexible_o_du/split_8/helpers/ru_sdr_factories.h"
#include "apps/units/flexible_o_du/split_helpers/du_low_cell_params.h"
#include "split_8_o_du_factory.h"
#include "split_8_o_du_unit_cli11_schema.h"
#include "split_8_o_du_unit_config_validator.h"
#include "split_8_o_du_unit_config_yaml_writer.h"
#include "split_8_o_du_unit_logger_registrator.h"

using namespace ocudu;

void split_8_o_du_application_unit_impl::on_loggers_registration()
{
  register_split_8_o_du_loggers(unit_cfg);
}

bool split_8_o_du_application_unit_impl::are_metrics_enabled() const
{
  return unit_cfg.odu_high_cfg.du_high_cfg.config.metrics.layers_cfg.are_metrics_enabled() ||
         unit_cfg.du_low_cfg.metrics_cfg.enable_du_low || unit_cfg.ru_cfg.metrics_cfg.enable_ru_metrics;
}

void split_8_o_du_application_unit_impl::on_configuration_parameters_autoderivation(CLI::App& app)
{
  autoderive_split_8_o_du_parameters_after_parsing(app, unit_cfg);
}

bool split_8_o_du_application_unit_impl::on_configuration_validation() const
{
  return validate_split_8_o_du_unit_config(unit_cfg);
}

split_8_o_du_application_unit_impl::split_8_o_du_application_unit_impl(std::string_view app_name)
{
  unit_cfg.odu_high_cfg.du_high_cfg.config.pcaps.f1ap.filename = fmt::format("/tmp/{}_f1ap.pcap", app_name);
  unit_cfg.odu_high_cfg.du_high_cfg.config.pcaps.f1u.filename  = fmt::format("/tmp/{}_f1u.pcap", app_name);
  unit_cfg.odu_high_cfg.du_high_cfg.config.pcaps.rlc.filename  = fmt::format("/tmp/{}_rlc.pcap", app_name);
  unit_cfg.odu_high_cfg.du_high_cfg.config.pcaps.mac.filename  = fmt::format("/tmp/{}_mac.pcap", app_name);
  // Note: do not update the default e2ap pcap filename.
}

void split_8_o_du_application_unit_impl::on_parsing_configuration_registration(CLI::App& app)
{
  configure_cli11_with_split_8_o_du_unit_config_schema(app, unit_cfg);
}

o_du_unit split_8_o_du_application_unit_impl::create_flexible_o_du_unit(const o_du_unit_dependencies& dependencies)
{
  ocudu_assert(du_high_exec_mapper && fapi_ctrl_exec && du_low_exec_mapper && sdr_exec_mapper,
               "Executor mappers must be created before the O-DU unit");
  return split8_du_factory(unit_cfg, *du_high_exec_mapper, *fapi_ctrl_exec, *du_low_exec_mapper, *sdr_exec_mapper)
      .create_flexible_o_du(dependencies);
}

odu::du_high_executor_mapper& split_8_o_du_application_unit_impl::get_du_high_executor_mapper()
{
  ocudu_assert(du_high_exec_mapper, "Executor mappers must be created before accessing them");
  return *du_high_exec_mapper;
}

du_pcap_executor_mapper& split_8_o_du_application_unit_impl::get_pcap_executors()
{
  ocudu_assert(pcap_exec_mapper, "Executor mappers must be created before accessing them");
  return *pcap_exec_mapper;
}

std::unique_ptr<flexible_o_du_application_unit> ocudu::create_flexible_o_du_application_unit(std::string_view app_name)
{
  return std::make_unique<split_8_o_du_application_unit_impl>(app_name);
}

void split_8_o_du_application_unit_impl::dump_config(YAML::Node& node) const
{
  fill_split_8_o_du_unit_config_in_yaml_schema(node, unit_cfg);
}

void split_8_o_du_application_unit_impl::fill_worker_manager_config(worker_manager_config& config)
{
  std::vector<du_low_cell_config> cell_params = generate_du_low_cell_params(unit_cfg.odu_high_cfg);

  exec_params.emplace(o_du_execution_params{.is_blocking_mode = unit_cfg.ru_cfg.device_driver == "zmq",
                                            .du_low_concurrency =
                                                generate_du_low_concurrency_config(unit_cfg.du_low_cfg, cell_params)});

  fill_du_high_worker_manager_config(config, unit_cfg.odu_high_cfg.du_high_cfg.config);
  fill_du_low_worker_manager_config(config, exec_params->is_blocking_mode, cell_params);
  fill_sdr_worker_manager_config(config, unit_cfg.ru_cfg);
}

void split_8_o_du_application_unit_impl::create_executor_mappers(const executor_mapper_dependencies& dependencies)
{
  ocudu_assert(exec_params, "The worker manager configuration must be filled before creating the executor mappers");
  const bool is_blocking_mode = exec_params->is_blocking_mode;

  du_high_exec_mapper = create_du_high_unit_executor_mapper(unit_cfg.odu_high_cfg.du_high_cfg.config,
                                                            !is_blocking_mode,
                                                            dependencies.workers,
                                                            dependencies.exec_metrics_channel_registry);

  fapi_ctrl_exec = create_fapi_ctrl_executor(dependencies.workers);

  du_low_exec_mapper = create_du_low_unit_executor_mapper(
      unit_cfg.du_low_cfg,
      generate_du_low_concurrency_config(unit_cfg.du_low_cfg, generate_du_low_cell_params(unit_cfg.odu_high_cfg)),
      is_blocking_mode,
      dependencies.workers,
      dependencies.exec_metrics_channel_registry);

  // In blocking mode, the lower PHY shares the DU low sequential executor.
  task_executor* sequential_exec = is_blocking_mode ? &get_du_low_sequential_executor(dependencies.workers) : nullptr;

  sdr_exec_mapper = create_sdr_executor_mapper(
      unit_cfg.ru_cfg, sequential_exec, dependencies.workers, dependencies.exec_metrics_channel_registry);

  pcap_exec_mapper = create_o_du_pcap_executor_mapper(unit_cfg.odu_high_cfg, dependencies.workers);
}
