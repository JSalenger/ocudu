// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ru_sdr_config.h"
#include "ocudu/ru/ru.h"
#include <memory>

namespace ocudu {

class executor_metrics_channel_registry;
class ru_sdr_executor_mapper;
class task_executor;
class worker_manager;
struct flexible_o_du_ru_dependencies;
struct flexible_o_du_ru_config;

/// Creates and returns a SDR RU with the given configuration and dependencies.
std::unique_ptr<radio_unit> create_sdr_radio_unit(const ru_sdr_unit_config&            ru_sdr_cfg,
                                                  const flexible_o_du_ru_config&       du_ru_config,
                                                  const flexible_o_du_ru_dependencies& ru_dependencies,
                                                  ru_sdr_executor_mapper&              exec_mapper);

/// Creates the SDR RU executor mapper on top of the workers required by fill_sdr_worker_manager_config().
std::unique_ptr<ru_sdr_executor_mapper>
create_sdr_executor_mapper(const ru_sdr_unit_config&          ru_cfg,
                           task_executor*                     sequential_exec,
                           worker_manager&                    workers,
                           executor_metrics_channel_registry* exec_metrics_channel_registry);

} // namespace ocudu
