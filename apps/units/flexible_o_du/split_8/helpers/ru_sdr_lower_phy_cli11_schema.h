// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "CLI/CLI11.hpp"

namespace ocudu {

struct ru_sdr_unit_config;

/// \brief Registers the application configuration of the lower physical layer of the SDR Radio Unit.
///
/// Lets a lower physical layer plugin add its own configuration sections to the application. OCUDU defines it as a
/// no-op unless \c OCUDU_HAS_LOWER_PHY_PLUGIN is defined for the \c ocudu_split_8_app_unit_helpers target. The SDR
/// Radio Unit schema calls it after registering its own sections.
///
/// \param[in] app        Application, where the plugin adds its sections.
/// \param[in] ru_sdr_cfg SDR Radio Unit application configuration. It is parsed after the call, and it must outlive the
///                       lower physical layer factories that the plugin creates.
void register_ru_sdr_lower_phy_cli11_schema(CLI::App& app, ru_sdr_unit_config& ru_sdr_cfg);

} // namespace ocudu
