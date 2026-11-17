// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "dynamic_o_du_application_unit_impl.h"
#include "apps/services/worker_manager/worker_manager.h"
#include "apps/units/flexible_o_du/o_du_high/du_high/du_high_config_translators.h"
#include "apps/units/flexible_o_du/o_du_high/o_du_high_unit_pcap_factory.h"
#include "apps/units/flexible_o_du/o_du_low/du_low_config_translator.h"
#include "apps/units/flexible_o_du/split_7_2/helpers/ru_ofh_factories.h"
#include "apps/units/flexible_o_du/split_8/helpers/ru_sdr_factories.h"
#include "apps/units/flexible_o_du/split_helpers/du_low_cell_params.h"
#include "apps/units/flexible_o_du/split_helpers/fapi_dummy/fapi_dummy_o_du_factory.h"
#include "dynamic_o_du_factory.h"
#include "dynamic_o_du_translators.h"
#include "dynamic_o_du_unit_cli11_schema.h"
#include "dynamic_o_du_unit_config_validator.h"
#include "dynamic_o_du_unit_config_yaml_writer.h"
#include "dynamic_o_du_unit_logger_registrator.h"

using namespace ocudu;

void dynamic_o_du_application_unit_impl::on_loggers_registration()
{
  register_dynamic_o_du_loggers(unit_cfg);
}

bool dynamic_o_du_application_unit_impl::are_metrics_enabled() const
{
  if (unit_cfg.odu_high_cfg.du_high_cfg.config.metrics.layers_cfg.are_metrics_enabled()) {
    return true;
  }

  const auto* odu_low = std::get_if<dynamic_o_du_low>(&unit_cfg.odu_low_cfg);
  if (odu_low == nullptr) {
    return false;
  }

  if (odu_low->du_low_cfg.metrics_cfg.enable_du_low) {
    return true;
  }

  if (auto* ru = std::get_if<ru_sdr_unit_config>(&odu_low->ru_cfg)) {
    return ru->metrics_cfg.enable_ru_metrics;
  }

  if (auto* ru = std::get_if<ru_ofh_unit_parsed_config>(&odu_low->ru_cfg)) {
    return ru->config.metrics_cfg.enable_ru_metrics;
  }

  if (auto* ru = std::get_if<ru_dummy_unit_config>(&odu_low->ru_cfg)) {
    return ru->metrics_cfg.enable_ru_metrics;
  }

  return false;
}

void dynamic_o_du_application_unit_impl::on_configuration_parameters_autoderivation(CLI::App& app)
{
  autoderive_dynamic_o_du_parameters_after_parsing(app, unit_cfg);
}

bool dynamic_o_du_application_unit_impl::on_configuration_validation() const
{
  return validate_dynamic_o_du_unit_config(unit_cfg);
}

dynamic_o_du_application_unit_impl::dynamic_o_du_application_unit_impl(std::string_view app_name)
{
  unit_cfg.odu_high_cfg.du_high_cfg.config.pcaps.f1ap.filename = fmt::format("/tmp/{}_f1ap.pcap", app_name);
  unit_cfg.odu_high_cfg.du_high_cfg.config.pcaps.f1u.filename  = fmt::format("/tmp/{}_f1u.pcap", app_name);
  unit_cfg.odu_high_cfg.du_high_cfg.config.pcaps.rlc.filename  = fmt::format("/tmp/{}_rlc.pcap", app_name);
  unit_cfg.odu_high_cfg.du_high_cfg.config.pcaps.mac.filename  = fmt::format("/tmp/{}_mac.pcap", app_name);
  // Note: do not update the default e2ap pcap filename.
}

void dynamic_o_du_application_unit_impl::on_parsing_configuration_registration(CLI::App& app)
{
  configure_cli11_with_dynamic_o_du_unit_config_schema(app, unit_cfg);
}

o_du_unit dynamic_o_du_application_unit_impl::create_flexible_o_du_unit(const o_du_unit_dependencies& dependencies)
{
  ocudu_assert(du_high_exec_mapper && fapi_ctrl_exec, "Executor mappers must be created before the O-DU unit");

  if (const auto* fapi_dummy_cfg = std::get_if<fapi_dummy_unit_config>(&unit_cfg.odu_low_cfg)) {
    return create_fapi_dummy_o_du(
        unit_cfg.odu_high_cfg, *fapi_dummy_cfg, *du_high_exec_mapper, *fapi_ctrl_exec, fapi_dummy_execs, dependencies);
  }

  ocudu_assert(du_low_exec_mapper, "Executor mappers must be created before the O-DU unit");
  return dynamic_o_du_factory(unit_cfg.odu_high_cfg,
                              std::get<dynamic_o_du_low>(unit_cfg.odu_low_cfg),
                              *du_high_exec_mapper,
                              *fapi_ctrl_exec,
                              *du_low_exec_mapper,
                              ofh_exec_mapper.get(),
                              dummy_exec_mapper.get(),
                              sdr_exec_mapper.get())
      .create_flexible_o_du(dependencies);
}

odu::du_high_executor_mapper& dynamic_o_du_application_unit_impl::get_du_high_executor_mapper()
{
  ocudu_assert(du_high_exec_mapper, "Executor mappers must be created before accessing them");
  return *du_high_exec_mapper;
}

du_pcap_executor_mapper& dynamic_o_du_application_unit_impl::get_pcap_executors()
{
  ocudu_assert(pcap_exec_mapper, "Executor mappers must be created before accessing them");
  return *pcap_exec_mapper;
}

std::unique_ptr<flexible_o_du_application_unit> ocudu::create_flexible_o_du_application_unit(std::string_view app_name)
{
  return std::make_unique<dynamic_o_du_application_unit_impl>(app_name);
}

void dynamic_o_du_application_unit_impl::dump_config(YAML::Node& node) const
{
  fill_dynamic_o_du_unit_config_in_yaml_schema(node, unit_cfg);
}

void dynamic_o_du_application_unit_impl::fill_worker_manager_config(worker_manager_config& config)
{
  exec_params = fill_dynamic_du_worker_manager_config(config, unit_cfg);
}

void dynamic_o_du_application_unit_impl::create_executor_mappers(const executor_mapper_dependencies& dependencies)
{
  ocudu_assert(exec_params, "The worker manager configuration must be filled before creating the executor mappers");
  const bool is_blocking_mode = exec_params->is_blocking_mode;

  const auto* odu_low    = std::get_if<dynamic_o_du_low>(&unit_cfg.odu_low_cfg);
  const auto* ru_sdr_cfg = (odu_low) ? std::get_if<ru_sdr_unit_config>(&odu_low->ru_cfg) : nullptr;

  du_high_exec_mapper = create_du_high_unit_executor_mapper(unit_cfg.odu_high_cfg.du_high_cfg.config,
                                                            !is_blocking_mode,
                                                            dependencies.workers,
                                                            dependencies.exec_metrics_channel_registry);

  fapi_ctrl_exec = create_fapi_ctrl_executor(dependencies.workers);

  pcap_exec_mapper = create_o_du_pcap_executor_mapper(unit_cfg.odu_high_cfg, dependencies.workers);

  // The FAPI dummy replaces the DU low and the Radio Unit.
  if (!odu_low) {
    fapi_dummy_execs = create_fapi_dummy_executors(unit_cfg.odu_high_cfg.du_high_cfg.config.cells_cfg.size(),
                                                   dependencies.workers,
                                                   dependencies.exec_metrics_channel_registry);
    return;
  }

  du_low_exec_mapper = create_du_low_unit_executor_mapper(
      odu_low->du_low_cfg,
      generate_du_low_concurrency_config(odu_low->du_low_cfg, generate_du_low_cell_params(unit_cfg.odu_high_cfg)),
      is_blocking_mode,
      dependencies.workers,
      dependencies.exec_metrics_channel_registry);

  if (const auto* ru_ofh = std::get_if<ru_ofh_unit_parsed_config>(&odu_low->ru_cfg)) {
    ofh_exec_mapper = create_ofh_executor_mapper(ru_ofh->config, dependencies.workers);
  } else if (ru_sdr_cfg) {
    // In blocking mode, the lower PHY shares the DU low sequential executor.
    task_executor* sequential_exec = is_blocking_mode ? &get_du_low_sequential_executor(dependencies.workers) : nullptr;
    sdr_exec_mapper                = create_sdr_executor_mapper(
        *ru_sdr_cfg, sequential_exec, dependencies.workers, dependencies.exec_metrics_channel_registry);
  } else if (std::holds_alternative<ru_dummy_unit_config>(odu_low->ru_cfg)) {
    dummy_exec_mapper = create_ru_dummy_executor_mapper(dependencies.workers.get_executor(ru_dummy_exec_name));
  }
}
