// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "apps/units/flexible_o_du/o_du_high/du_high/du_high_config_cli11_schema.h"
#include "apps/units/flexible_o_du/o_du_high/du_high/du_high_config_summary.h"
#include <gtest/gtest.h>

using namespace ocudu;

TEST(du_high_config_summary_test, default_cell_summary_holds_derived_values)
{
  CLI::App              app{"du_high_config_summary_test"};
  du_high_parsed_config parsed_cfg;
  configure_cli11_with_du_high_config_schema(app, parsed_cfg);
  app.parse(std::vector<std::string>{});
  parsed_cfg.config.cells_cfg.resize(1);
  du_high_unit_config cfg = parsed_cfg.config;
  autoderive_du_high_parameters_after_parsing(cfg);

  const std::string summary = build_du_high_config_summary(cfg);

  // The default cell is band n7 at ARFCN 536020 with the default PCI.
  EXPECT_NE(summary.find("\"cells\":[{"), std::string::npos) << summary;
  EXPECT_NE(summary.find("\"dl_arfcn\":536020"), std::string::npos) << summary;
  EXPECT_NE(summary.find("\"ssb_arfcn\":"), std::string::npos) << summary;
  EXPECT_NE(summary.find("\"coreset0_index\":"), std::string::npos) << summary;
  EXPECT_NE(summary.find("\"prach_config_index\":"), std::string::npos) << summary;
  EXPECT_NE(summary.find("\"sibs\":[]"), std::string::npos) << summary;
  EXPECT_EQ(summary.front(), '{');
  EXPECT_EQ(summary.back(), '}');
}
