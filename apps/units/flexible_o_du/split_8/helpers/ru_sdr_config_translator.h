// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "apps/units/flexible_o_du/split_8/helpers/ru_sdr_config.h"
#include "apps/units/flexible_o_du/split_helpers/flexible_o_du_configs.h"
#include "ocudu/adt/format.h"
#include "ocudu/ru/sdr/ru_sdr_configuration.h"
#include <string>
#include <string_view>

namespace ocudu {

struct worker_manager_config;

/// Queue name of the SDR radio worker executor.
inline constexpr const char* sdr_radio_exec_name = "radio_exec";

/// \brief Returns the thread name of a lower PHY worker of the given cell.
///
/// \param suffix Worker role: "" for the single profile, "_tx", "_rx" or "_ul" otherwise.
inline std::string get_sdr_lower_phy_worker_name(std::string_view suffix, unsigned cell_id)
{
  return fmt::format("lower_phy{}#{}", suffix, cell_id);
}

/// \brief Returns the queue name of a lower PHY worker executor of the given cell.
///
/// \param suffix Worker role: "" for the single profile, "_tx", "_rx" or "_ul" otherwise.
inline std::string get_sdr_lower_phy_exec_name(std::string_view suffix, unsigned cell_id)
{
  return fmt::format("lower_phy{}_exec#{}", suffix, cell_id);
}

/// Converts and returns the given RU SDR application unit configuration to a SDR RU configuration.
ru_sdr_configuration generate_ru_sdr_config(const ru_sdr_unit_config&                        ru_cfg,
                                            span<const flexible_o_du_ru_config::cell_config> cells,
                                            unsigned                                         max_processing_delay_slots,
                                            const std::string&                               dft_processor_type);

/// Fills the SDR worker manager parameters of the given worker manager configuration.
void fill_sdr_worker_manager_config(worker_manager_config& config, const ru_sdr_unit_config& ru_cfg);

/// Returns the effective lower PHY thread profile. The ZMQ driver always uses the blocking profile.
lower_phy_thread_profile get_sdr_lower_phy_profile(const ru_sdr_unit_config& ru_cfg);

} // namespace ocudu
