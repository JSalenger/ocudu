// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "tests/test_doubles/scheduler/cell_config_builder_profiles.h"
#include "ocudu/du/du_cell_config_helpers.h"
#include "ocudu/du/du_cell_config_validation.h"
#include "ocudu/du/du_update_config_helpers.h"
#include "ocudu/scheduler/config/serving_cell_config_factory.h"
#include <gtest/gtest.h>

using namespace ocudu;

namespace {

class du_cell_config_srs_validation_test : public ::testing::Test
{
protected:
  du_cell_config_srs_validation_test()
  {
    cell_config_builder_params params = cell_config_builder_profiles::create(duplex_mode::TDD);
    // The special slot has 2 UL symbols.
    params.tdd_ul_dl_cfg_common = tdd_ul_dl_config_common{subcarrier_spacing::kHz30, {10, 6, 10, 3, 2}};
    cell_cfg                    = config_helpers::make_default_du_cell_config(params);

    srs_builder_params& srs_cfg = cell_cfg.ran.init_bwp.srs_cfg.emplace();
    srs_cfg.srs_type_enabled    = srs_type::aperiodic;

    // The PUCCH resources must leave the last symbols of the slot free for the SRS, otherwise another check fails
    // first.
    pucch_helper::cap_pucch_symbols(cell_cfg.ran.init_bwp.pucch.resources,
                                    config_helpers::compute_max_nof_pucch_symbols(srs_cfg).value());
  }

  odu::du_cell_config cell_cfg;
};

} // namespace

TEST_F(du_cell_config_srs_validation_test, when_aperiodic_srs_resources_are_longer_than_the_special_slot_then_invalid)
{
  cell_cfg.ran.init_bwp.srs_cfg->nof_symbols = srs_nof_symbols::n4;

  const auto result = is_du_cell_config_valid(cell_cfg);
  ASSERT_FALSE(result.has_value());
  ASSERT_NE(result.error().find("do not fit in the UL symbols of the special slot"), std::string::npos)
      << result.error();
}
