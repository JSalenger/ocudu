// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "apps/units/flexible_o_du/o_du_unit.h"
#include "apps/units/flexible_o_du/split_helpers/flexible_o_du_configs.h"
#include "ocudu/ru/ru.h"

namespace ocudu {

namespace odu {
class du_high_executor_mapper;
class du_low_executor_mapper;
} // namespace odu

class flexible_o_du_metrics_notifier;
class task_executor;

/// Flexible O-RAN DU factory interface.
class flexible_o_du_factory
{
  const flexible_o_du_unit_config config;
  /// DU high executor mapper.
  odu::du_high_executor_mapper& du_high_exec_mapper;
  /// Executor of the FAPI control procedures.
  task_executor& fapi_ctrl_exec;
  /// DU low executor mapper.
  odu::du_low_executor_mapper& du_low_exec_mapper;

public:
  flexible_o_du_factory(const flexible_o_du_unit_config& config_,
                        odu::du_high_executor_mapper&    du_high_exec_mapper_,
                        task_executor&                   fapi_ctrl_exec_,
                        odu::du_low_executor_mapper&     du_low_exec_mapper_) :
    config(config_),
    du_high_exec_mapper(du_high_exec_mapper_),
    fapi_ctrl_exec(fapi_ctrl_exec_),
    du_low_exec_mapper(du_low_exec_mapper_)
  {
  }
  virtual ~flexible_o_du_factory() = default;

  /// Creates a flexible O-RAN DU using the given dependencies and configuration.
  o_du_unit create_flexible_o_du(const o_du_unit_dependencies& dependencies);

private:
  /// Creates a Radio Unit using the given config and dependencies.
  virtual std::unique_ptr<radio_unit> create_radio_unit(const flexible_o_du_ru_config&       ru_config,
                                                        const flexible_o_du_ru_dependencies& ru_dependencies) = 0;
};

} // namespace ocudu
