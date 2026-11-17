// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "apps/units/flexible_o_du/split_helpers/flexible_o_du_factory.h"
#include "split_7_2_o_du_unit_config.h"

namespace ocudu {

class ru_ofh_executor_mapper;

/// Split 7.2 O-RAN DU factory.
class split_7_2_o_du_factory : public flexible_o_du_factory
{
  const split_7_2_o_du_unit_config& unit_config;
  ru_ofh_executor_mapper&           ofh_exec_mapper;

public:
  split_7_2_o_du_factory(const split_7_2_o_du_unit_config& config_,
                         odu::du_high_executor_mapper&     du_high_exec_mapper_,
                         task_executor&                    fapi_ctrl_exec_,
                         odu::du_low_executor_mapper&      du_low_exec_mapper_,
                         ru_ofh_executor_mapper&           ofh_exec_mapper_) :
    flexible_o_du_factory(
        {config_.odu_high_cfg,
         config_.du_low_cfg,
         {config_.ru_cfg.config.metrics_cfg.metrics_cfg, config_.ru_cfg.config.metrics_cfg.enable_ru_metrics}},
        du_high_exec_mapper_,
        fapi_ctrl_exec_,
        du_low_exec_mapper_),
    unit_config(config_),
    ofh_exec_mapper(ofh_exec_mapper_)
  {
  }

private:
  std::unique_ptr<radio_unit> create_radio_unit(const flexible_o_du_ru_config&       ru_config,
                                                const flexible_o_du_ru_dependencies& ru_dependencies) override;
};

} // namespace ocudu
