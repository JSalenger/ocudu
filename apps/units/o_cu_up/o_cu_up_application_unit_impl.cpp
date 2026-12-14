// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "o_cu_up_application_unit_impl.h"
#include "cu_up/cu_up_logger_registrator.h"
#include "cu_up/cu_up_unit_config_cli11_schema.h"
#include "cu_up/cu_up_unit_config_translators.h"
#include "cu_up/cu_up_unit_config_validator.h"
#include "cu_up/cu_up_unit_config_yaml_writer.h"
#include "e2/o_cu_up_e2_config_cli11_schema.h"
#include "e2/o_cu_up_e2_config_yaml_writer.h"
#include "o_cu_up_builder.h"
#include "o_cu_up_unit_config.h"
#include "pcap_factory.h"

using namespace ocudu;

o_cu_up_application_unit_impl::o_cu_up_application_unit_impl(std::string_view app_name)
{
  unit_cfg.cu_up_cfg.pcap_cfg.ngu.filename  = fmt::format("/tmp/{}_ngu.pcap", app_name);
  unit_cfg.cu_up_cfg.pcap_cfg.f1u.filename  = fmt::format("/tmp/{}_f1u.pcap", app_name);
  unit_cfg.cu_up_cfg.pcap_cfg.xnu.filename  = fmt::format("/tmp/{}_xnu.pcap", app_name);
  unit_cfg.cu_up_cfg.pcap_cfg.e1ap.filename = fmt::format("/tmp/{}_e1ap.pcap", app_name);
}

void o_cu_up_application_unit_impl::on_parsing_configuration_registration(CLI::App& app)
{
  configure_cli11_with_cu_up_unit_config_schema(app, unit_cfg.cu_up_cfg);
  configure_cli11_with_o_cu_up_e2_config_schema(app, unit_cfg.e2_cfg);
}

void o_cu_up_application_unit_impl::on_configuration_parameters_autoderivation(CLI::App& app)
{
  autoderive_o_cu_up_e2_parameters_after_parsing(unit_cfg.e2_cfg);
}

bool o_cu_up_application_unit_impl::on_configuration_validation(bool tracing_enabled) const
{
  return validate_cu_up_unit_config(unit_cfg.cu_up_cfg, tracing_enabled);
}

void o_cu_up_application_unit_impl::on_loggers_registration()
{
  register_cu_up_loggers(unit_cfg.cu_up_cfg.loggers);
}

bool o_cu_up_application_unit_impl::are_metrics_enabled() const
{
  return unit_cfg.cu_up_cfg.metrics.layers_cfg.are_metrics_enabled();
}

o_cu_up_unit o_cu_up_application_unit_impl::create_o_cu_up_unit(const o_cu_up_unit_dependencies& dependencies)
{
  ocudu_assert(exec_mapper, "Executor mappers must be created before the O-CU-UP unit");

  o_cu_up_unit unit = build_o_cu_up(unit_cfg, *exec_mapper, dependencies);

  register_executor_mappers(dependencies.workers);

  return unit;
}

ocuup::cu_up_executor_mapper& o_cu_up_application_unit_impl::get_executor_mapper()
{
  ocudu_assert(exec_mapper, "Executor mappers must be created before accessing them");
  return *exec_mapper;
}

cu_up_pcap_executor_mapper& o_cu_up_application_unit_impl::get_pcap_executors()
{
  ocudu_assert(pcap_exec_mapper, "Executor mappers must be created before accessing them");
  return *pcap_exec_mapper;
}

void o_cu_up_application_unit_impl::dump_config(YAML::Node& node) const
{
  fill_cu_up_config_in_yaml_schema(node, unit_cfg.cu_up_cfg);
  fill_o_cu_up_e2_config_in_yaml_schema(node, unit_cfg.e2_cfg);
}

void o_cu_up_application_unit_impl::fill_worker_manager_config(worker_manager_config& config)
{
  // The O-CU-UP runs on the main pool only, so it has no worker requirements.
}

void o_cu_up_application_unit_impl::create_executor_mappers(const executor_mapper_dependencies& dependencies)
{
  exec_mapper = create_cu_up_unit_executor_mapper(
      unit_cfg.cu_up_cfg, dependencies.workers, dependencies.timers, dependencies.exec_metrics_channel_registry);

  pcap_exec_mapper = create_o_cu_up_pcap_executor_mapper(unit_cfg, dependencies.workers);
}

void o_cu_up_application_unit_impl::register_executor_mappers(worker_manager& workers)
{
  workers.register_executor_mapper(std::move(pcap_exec_mapper));
  workers.register_executor_mapper(std::move(exec_mapper));
}

std::unique_ptr<o_cu_up_application_unit> ocudu::create_o_cu_up_application_unit(std::string_view app_name)
{
  return std::make_unique<o_cu_up_application_unit_impl>(app_name);
}
