// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "apps/units/flexible_o_du/split_dynamic/dynamic_o_du_unit_config.h"
#include "apps/units/flexible_o_du/split_helpers/flexible_o_du_factory.h"

namespace ocudu {

class ru_dummy_executor_mapper;
class ru_ofh_executor_mapper;
class ru_sdr_executor_mapper;

/// Dynamic O-RAN DU factory.
class dynamic_o_du_factory : public flexible_o_du_factory
{
  const dynamic_o_du_low& odu_low_cfg;
  /// Open Fronthaul RU executor mapper, or nullptr if the Radio Unit is not Open Fronthaul.
  ru_ofh_executor_mapper* ofh_exec_mapper;
  /// Dummy RU executor mapper, or nullptr if the Radio Unit is not dummy.
  ru_dummy_executor_mapper* dummy_exec_mapper;
  /// SDR RU executor mapper, or nullptr if the Radio Unit is not SDR.
  ru_sdr_executor_mapper* sdr_exec_mapper;

public:
  dynamic_o_du_factory(const o_du_high_unit_config&  odu_high_cfg,
                       const dynamic_o_du_low&       odu_low_cfg_,
                       odu::du_high_executor_mapper& du_high_exec_mapper_,
                       task_executor&                fapi_ctrl_exec_,
                       odu::du_low_executor_mapper&  du_low_exec_mapper_,
                       ru_ofh_executor_mapper*       ofh_exec_mapper_,
                       ru_dummy_executor_mapper*     dummy_exec_mapper_,
                       ru_sdr_executor_mapper*       sdr_exec_mapper_);

private:
  std::unique_ptr<radio_unit> create_radio_unit(const flexible_o_du_ru_config&       ru_config,
                                                const flexible_o_du_ru_dependencies& ru_dependencies) override;
};

} // namespace ocudu
