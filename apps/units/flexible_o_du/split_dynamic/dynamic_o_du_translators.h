// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "apps/units/flexible_o_du/split_helpers/flexible_o_du_configs.h"
#include "apps/units/flexible_o_du/split_helpers/o_du_execution_params.h"
#include "ocudu/adt/span.h"
#include "ocudu/ru/dummy/ru_dummy_configuration.h"

namespace ocudu {

struct dynamic_o_du_unit_config;
struct ru_dummy_unit_config;
struct worker_manager_config;

/// Queue name of the dummy Radio Unit worker executor.
inline constexpr const char* ru_dummy_exec_name = "ru_dummy_exec";

/// Generates the dummy RU configuration from the given application unit configuration.
ru_dummy_configuration generate_ru_dummy_config(const ru_dummy_unit_config&                      ru_cfg,
                                                span<const flexible_o_du_ru_config::cell_config> du_cells,
                                                unsigned max_processing_delay_slots);

/// \brief Fills the dynamic DU worker manager parameters of the given worker manager configuration.
///
/// \return The execution decisions the worker requirements were derived from. The executor mappers must be created
///         from them.
o_du_execution_params fill_dynamic_du_worker_manager_config(worker_manager_config&          config,
                                                            const dynamic_o_du_unit_config& unit_cfg);

} // namespace ocudu
