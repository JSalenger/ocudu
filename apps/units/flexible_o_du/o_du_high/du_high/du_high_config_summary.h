// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "du_high_config.h"
#include <string>

namespace ocudu {

/// \brief Returns a JSON summary of the values the DU derives for each configured cell.
///
/// The summary holds the cell identity, the frequency raster values (SSB, Point A), CORESET0 and SearchSpace0, PRACH
/// and the SIBs the cell broadcasts. The configuration must have been validated and auto-derived.
std::string build_du_high_config_summary(const du_high_unit_config& config);

} // namespace ocudu
