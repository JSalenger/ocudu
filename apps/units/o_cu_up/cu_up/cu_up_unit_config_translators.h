// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/cu_up/cu_up_config.h"

namespace ocudu {

namespace ocuup {
class cu_up_executor_mapper;
} // namespace ocuup

class executor_metrics_channel_registry;
class timer_manager;
class worker_manager;
struct cu_up_unit_config;

/// Converts and returns the given gnb application configuration to a CU-UP configuration.
ocuup::cu_up_config generate_cu_up_config(const cu_up_unit_config& config);

/// Converts and returns the given gnb application QoS configuration to a CU-UP configuration.
std::map<five_qi_t, ocuup::cu_up_qos_config> generate_cu_up_qos_config(const cu_up_unit_config& cu_up_config);

/// \brief Creates the CU-UP executor mapper on top of the main pool of the given worker manager.
///
/// \param unit_cfg                      CU-UP unit configuration.
/// \param workers                       Worker manager.
/// \param timers                        Application timers.
/// \param exec_metrics_channel_registry Executor metrics channel registry, or nullptr to disable executor metrics.
std::unique_ptr<ocuup::cu_up_executor_mapper>
create_cu_up_unit_executor_mapper(const cu_up_unit_config&           unit_cfg,
                                  worker_manager&                    workers,
                                  timer_manager&                     timers,
                                  executor_metrics_channel_registry* exec_metrics_channel_registry);

} // namespace ocudu
