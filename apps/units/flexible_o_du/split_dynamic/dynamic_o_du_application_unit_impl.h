// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "apps/helpers/pcap/pcap_executor_mapper.h"
#include "apps/units/flexible_o_du/flexible_o_du_application_unit.h"
#include "apps/units/flexible_o_du/split_helpers/fapi_dummy/fapi_dummy_o_du_factory.h"
#include "apps/units/flexible_o_du/split_helpers/o_du_execution_params.h"
#include "dynamic_o_du_unit_config.h"
#include "ocudu/du/du_high/du_high_executor_mapper.h"
#include "ocudu/du/du_low/du_low_executor_mapper.h"
#include "ocudu/ru/dummy/ru_dummy_executor_mapper.h"
#include "ocudu/ru/ofh/ru_ofh_executor_mapper.h"
#include "ocudu/ru/sdr/ru_sdr_executor_mapper.h"
#include <memory>
#include <optional>

namespace ocudu {
/// \brief Dynamic O-RAN DU application unit implementation.
///
/// An O-RAN DU of type Dynamic adds support to all the types of Radio Units.
class dynamic_o_du_application_unit_impl : public flexible_o_du_application_unit
{
public:
  explicit dynamic_o_du_application_unit_impl(std::string_view app_name);

  // See interface for documentation.
  void on_parsing_configuration_registration(CLI::App& app) override;

  // See interface for documentation.
  void on_configuration_parameters_autoderivation(CLI::App& app) override;

  // See interface for documentation.
  bool on_configuration_validation() const override;

  // See interface for documentation.
  void on_loggers_registration() override;

  // See interface for documentation.
  bool are_metrics_enabled() const override;

  // See interface for documentation.
  o_du_unit create_flexible_o_du_unit(const o_du_unit_dependencies& dependencies) override;

  // See interface for documentation.
  o_du_high_unit_config&       get_o_du_high_unit_config() override { return unit_cfg.odu_high_cfg; }
  const o_du_high_unit_config& get_o_du_high_unit_config() const override { return unit_cfg.odu_high_cfg; }

  // See interface for documentation.
  odu::du_high_executor_mapper& get_du_high_executor_mapper() override;

  // See interface for documentation.
  du_pcap_executor_mapper& get_pcap_executors() override;

  // See interface for documentation.
  void dump_config(YAML::Node& node) const override;

  // See interface for documentation.
  void fill_worker_manager_config(worker_manager_config& config) override;

  // See interface for documentation.
  void create_executor_mappers(const executor_mapper_dependencies& dependencies) override;

private:
  dynamic_o_du_unit_config unit_cfg;
  /// Execution decisions, set in fill_worker_manager_config().
  std::optional<o_du_execution_params> exec_params;
  /// DU high executor mapper.
  std::unique_ptr<odu::du_high_executor_mapper> du_high_exec_mapper;
  /// FAPI dummy executors. Only created when the O-DU low is a FAPI dummy.
  fapi_dummy_executors fapi_dummy_execs;
  /// DU low executor mapper. Not created when the O-DU low is a FAPI dummy.
  std::unique_ptr<odu::du_low_executor_mapper> du_low_exec_mapper;
  /// Open Fronthaul RU executor mapper. Only created when the Radio Unit is Open Fronthaul.
  std::unique_ptr<ru_ofh_executor_mapper> ofh_exec_mapper;
  /// Dummy RU executor mapper. Only created when the Radio Unit is dummy.
  std::unique_ptr<ru_dummy_executor_mapper> dummy_exec_mapper;
  /// SDR RU executor mapper. Only created when the Radio Unit is SDR.
  std::unique_ptr<ru_sdr_executor_mapper> sdr_exec_mapper;
  /// PCAP executor mapper.
  std::unique_ptr<pcap_executor_mapper_impl> pcap_exec_mapper;
  /// FAPI control executor.
  std::unique_ptr<task_executor> fapi_ctrl_exec;
};

} // namespace ocudu
