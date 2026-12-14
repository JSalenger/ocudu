// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "apps/units/flexible_o_du/o_du_low/du_low_config_translator.h"
#include <vector>

namespace ocudu {

struct o_du_high_unit_config;

/// Generates the DU low cell parameters from the DU high cells of the given O-DU high configuration.
std::vector<du_low_cell_config> generate_du_low_cell_params(const o_du_high_unit_config& odu_high_cfg);

} // namespace ocudu
