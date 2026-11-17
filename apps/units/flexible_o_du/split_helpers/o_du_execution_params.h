// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "apps/units/flexible_o_du/o_du_low/du_low_config_translator.h"

namespace ocudu {

/// \brief Execution decisions of a flexible O-DU unit.
///
/// Derived once in fill_worker_manager_config(), where the worker requirements are filled, and used as they are in
/// create_executor_mappers(), so that the requirements and the executor mappers cannot disagree.
struct o_du_execution_params {
  /// Set to true if the DU high, DU low and Radio Unit run in blocking mode.
  bool is_blocking_mode = false;
  /// DU low channel concurrency.
  du_low_concurrency_config du_low_concurrency = {};
};

} // namespace ocudu
