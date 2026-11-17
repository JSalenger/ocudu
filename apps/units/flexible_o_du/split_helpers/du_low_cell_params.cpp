// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "du_low_cell_params.h"
#include "apps/units/flexible_o_du/o_du_high/o_du_high_unit_config.h"
#include "ocudu/ran/bs_channel_bandwidth.h"
#include "ocudu/ran/pusch/pusch_constants.h"

using namespace ocudu;

/// Derives the ratio between the number of UL slots and the TDD period. Returns 1 (all slots are UL) for FDD.
static double derive_ul_ratio(const std::optional<du_high_unit_tdd_ul_dl_config>& tdd_cfg)
{
  if (!tdd_cfg.has_value()) {
    return 1.0;
  }

  unsigned period_slots = tdd_cfg->pattern1.dl_ul_period_slots;
  unsigned nof_ul_slots = tdd_cfg->pattern1.nof_ul_slots + ((tdd_cfg->pattern1.nof_ul_symbols != 0) ? 1 : 0);
  if (tdd_cfg->pattern2.has_value()) {
    period_slots += tdd_cfg->pattern2->dl_ul_period_slots;
    nof_ul_slots += tdd_cfg->pattern2->nof_ul_slots + ((tdd_cfg->pattern2->nof_ul_symbols != 0) ? 1 : 0);
  }

  return static_cast<double>(nof_ul_slots) / static_cast<double>(period_slots);
}

std::vector<du_low_cell_config> ocudu::generate_du_low_cell_params(const o_du_high_unit_config& odu_high_cfg)
{
  const auto& cells_cfg = odu_high_cfg.du_high_cfg.config.cells_cfg;

  std::vector<du_low_cell_config> cell_params;
  cell_params.reserve(cells_cfg.size());
  for (const auto& cell : cells_cfg) {
    cell_params.push_back(du_low_cell_config{
        .nof_dl_antennas = cell.cell.nof_antennas_dl,
        .nof_ul_antennas = cell.cell.nof_antennas_ul,
        .channel_bw_mhz  = bs_channel_bandwidth_to_MHz(cell.cell.channel_bw_mhz),
        .pusch_max_nof_layers =
            cell.cell.pusch_cfg.enable_transform_precoding
                ? 1U
                : std::min({cell.cell.nof_antennas_ul, pusch_constants::MAX_NOF_LAYERS, cell.cell.pusch_cfg.max_rank}),
        .ul_ratio = derive_ul_ratio(cell.cell.tdd_ul_dl_cfg),
    });
  }

  return cell_params;
}
