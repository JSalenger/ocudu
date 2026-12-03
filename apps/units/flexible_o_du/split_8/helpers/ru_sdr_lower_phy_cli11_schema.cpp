// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "ru_sdr_lower_phy_cli11_schema.h"

using namespace ocudu;

#ifndef OCUDU_HAS_LOWER_PHY_PLUGIN

void ocudu::register_ru_sdr_lower_phy_cli11_schema(CLI::App& /* app */, ru_sdr_unit_config& /* ru_sdr_cfg */)
{
  // The OCUDU lower PHY has no configuration of its own.
}

#endif // OCUDU_HAS_LOWER_PHY_PLUGIN
