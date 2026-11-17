// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

namespace ocudu {

struct expert_execution_appconfig;
struct worker_manager_main_pool_config;

/// Fills the given main pool configuration from the expert execution configuration of the application.
void fill_worker_manager_main_pool_config(worker_manager_main_pool_config&  config,
                                          const expert_execution_appconfig& exec_cfg);

} // namespace ocudu
