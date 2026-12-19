// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "du_high_config_summary.h"
#include "du_high_config_translators.h"
#include "ocudu/adt/format.h"
#include "ocudu/ran/sib/system_info_config.h"
#include <fmt/format.h>

using namespace ocudu;

std::string ocudu::build_du_high_config_summary(const du_high_unit_config& config)
{
  const std::vector<odu::du_cell_config> cells = generate_du_cell_config(config);

  std::string out = "{\"cells\":[";
  for (unsigned i = 0, e = cells.size(); i != e; ++i) {
    const odu::du_cell_config& cell    = cells[i];
    const auto&                dl      = cell.ran.dl_cfg_common;
    const auto&                pdcch   = dl.init_dl_bwp.pdcch_common;
    const auto&                ul_bwp  = cell.ran.ul_cfg_common.init_ul_bwp;
    const auto                 coreset = pdcch.get_coreset0();
    const auto                 ss0     = pdcch.get_searchspace0();

    fmt::format_to(std::back_inserter(out),
                   "{}{{\"pci\":{},\"plmn\":\"{}\",\"tac\":{},\"dl_arfcn\":{},\"ssb_arfcn\":{},\"point_a_arfcn\":{},"
                   "\"offset_to_point_a\":{}",
                   i == 0 ? "" : ",",
                   cell.ran.pci,
                   cell.nr_cgi.plmn_id.to_string(),
                   cell.tac,
                   cell.ran.dl_carrier.arfcn_f_ref,
                   dl.freq_info_dl.absolute_frequency_ssb,
                   dl.freq_info_dl.absolute_freq_point_a,
                   dl.freq_info_dl.offset_to_point_a);
    fmt::format_to(std::back_inserter(out), ",\"nof_dl_antennas\":{}", cell.ran.dl_carrier.nof_ant);
    if (not dl.freq_info_dl.scs_carrier_list.empty()) {
      const auto& carrier = dl.freq_info_dl.scs_carrier_list.front();
      fmt::format_to(std::back_inserter(out),
                     ",\"carrier_prbs\":{},\"scs_khz\":{}",
                     carrier.carrier_bandwidth,
                     scs_to_khz(carrier.scs));
    }
    if (coreset.has_value()) {
      fmt::format_to(std::back_inserter(out), ",\"coreset0_index\":{}", unsigned{coreset.value().value()});
    }
    if (ss0.has_value()) {
      fmt::format_to(std::back_inserter(out), ",\"searchspace0_index\":{}", unsigned{ss0.value().value()});
    }
    if (ul_bwp.rach_cfg_common.has_value()) {
      fmt::format_to(std::back_inserter(out),
                     ",\"prach_config_index\":{}",
                     static_cast<unsigned>(ul_bwp.rach_cfg_common->rach_cfg_generic.prach_config_index));
    }
    out += ",\"sibs\":[";
    if (cell.si.si_config.has_value()) {
      bool first = true;
      for (const auto& sib : cell.si.si_config->sibs) {
        fmt::format_to(
            std::back_inserter(out), "{}{}", first ? "" : ",", static_cast<unsigned>(get_sib_info_type(sib.content)));
        first = false;
      }
    }
    out += "]}";
  }
  out += "]}";
  return out;
}
