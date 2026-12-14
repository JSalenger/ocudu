// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "apps/units/application_unit.h"
#include "ocudu/adt/span.h"

namespace ocudu {

/// Builds the execution mappers of the given application units.
inline void build_executor_mappers(const executor_mapper_dependencies&                  dependencies,
                                   span<const std::reference_wrapper<application_unit>> units)
{
  for (const auto& unit : units) {
    unit.get().create_executor_mappers(dependencies);
  }
}

} // namespace ocudu
