// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

namespace ocudu {

/// Common interface meant to be shared by all executor mappers.
class base_executor_mapper
{
public:
  virtual ~base_executor_mapper() = default;
};

} // namespace ocudu
