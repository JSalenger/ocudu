// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "apps/helpers/pcap/pcap_executor_mapper.h"
#include "apps/units/flexible_o_du/flexible_o_du_application_unit.h"
#include "split6_o_du_unit_config.h"
#include "split6_plugin.h"
#include "ocudu/du/du_high/du_high_executor_mapper.h"

namespace ocudu {

/// O-RAN DU Split6 application unit implementation.
class split6_o_du_application_unit_impl : public flexible_o_du_application_unit
{
public:
  split6_o_du_application_unit_impl(std::string_view app_name, std::unique_ptr<split6_plugin> plugin_);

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
  split6_o_du_unit_config        unit_cfg;
  std::unique_ptr<split6_plugin> plugin;
  /// DU high executor mapper.
  std::unique_ptr<odu::du_high_executor_mapper> du_high_exec_mapper;
  /// PCAP executor mapper.
  std::unique_ptr<pcap_executor_mapper_impl> pcap_exec_mapper;
  /// FAPI control executor.
  std::unique_ptr<task_executor> fapi_ctrl_exec;
};

} // namespace ocudu
