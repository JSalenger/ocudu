// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "apps/services/metrics/metrics_channel.h"
#include "apps/units/application_unit.h"
#include "apps/units/flexible_o_du/split_helpers/o_du_execution_params.h"
#include "split6_o_du_low_plugin.h"
#include "split6_o_du_low_unit_config.h"
#include "ocudu/du/du_low/du_low_executor_mapper.h"
#include "ocudu/du/du_operation_controller.h"
#include "ocudu/ru/ofh/ru_ofh_executor_mapper.h"
#include "ocudu/ru/sdr/ru_sdr_executor_mapper.h"
#include <memory>
#include <optional>

namespace ocudu {

class timer_manager;
class worker_manager;

namespace app_services {
class remote_server_metrics_gateway;
} // namespace app_services

struct split6_o_du_low_unit {
  std::unique_ptr<du_operation_controller> odu_low;
};

/// O-RAN DU low Split6 application unit implementation.
class split6_o_du_low_application_unit_impl : public application_unit
{
public:
  split6_o_du_low_application_unit_impl(std::string_view app_name, std::unique_ptr<split6_o_du_low_plugin> plugin_);

  // See interface for documentation.
  void on_parsing_configuration_registration(CLI::App& app) override;

  // See interface for documentation.
  void on_configuration_parameters_autoderivation(CLI::App& app) override;

  /// Validates the configuration of this application unit. Returns true on success, otherwise false.
  bool on_configuration_validation() const;

  // See interface for documentation.
  void on_loggers_registration() override;

  // See interface for documentation.
  bool are_metrics_enabled() const override;

  // See interface for documentation.
  void dump_config(YAML::Node& node) const override;

  // See interface for documentation.
  void fill_worker_manager_config(worker_manager_config& config) override;

  // See interface for documentation.
  void create_executor_mappers(const executor_mapper_dependencies& dependencies) override;

  /// Creates and returns the low FAPI control adaptor of this application unit.
  split6_o_du_low_unit create_flexible_o_du_low(worker_manager&                              workers,
                                                app_services::metrics_channel_collection&    metrics_channels,
                                                app_services::remote_server_metrics_gateway* remote_metrics_gateway,
                                                timer_manager&                               timers,
                                                ocudulog::basic_logger&                      logger);

private:
  split6_o_du_low_unit_config             unit_cfg;
  std::unique_ptr<split6_o_du_low_plugin> plugin;
  /// Execution decisions, set in fill_worker_manager_config().
  std::optional<o_du_execution_params> exec_params;
  /// DU low executor mapper.
  std::unique_ptr<odu::du_low_executor_mapper> du_low_exec_mapper;
  /// Open Fronthaul RU executor mapper. Only created when the Radio Unit is Open Fronthaul.
  std::unique_ptr<ru_ofh_executor_mapper> ofh_exec_mapper;
  /// SDR RU executor mapper. Only created when the Radio Unit is SDR.
  std::unique_ptr<ru_sdr_executor_mapper> sdr_exec_mapper;
  /// Split 6 FAPI executor, running on the dedicated split 6 worker or on a main pool strand.
  task_executor* split6_exec = nullptr;
  /// \brief Split 6 FAPI strand on the main pool, only created when the plugin does not use the dedicated worker.
  ///
  /// Declared before split6_exec_decorator, which may wrap it, so that it is destroyed after the decorator.
  std::unique_ptr<task_executor> split6_exec_storage;
  /// Metrics decorator of the split 6 FAPI executor. Only created when executor metrics are enabled.
  std::unique_ptr<task_executor> split6_exec_decorator;
  /// Split 6 control executor, a strand on the main pool, wrapped with a metrics decorator if executor metrics are
  /// enabled.
  std::unique_ptr<task_executor> split6_ctrl_exec;
};

std::unique_ptr<split6_o_du_low_application_unit_impl>
create_flexible_o_du_low_application_unit(std::string_view app_name);

} // namespace ocudu
