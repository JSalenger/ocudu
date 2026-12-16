// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "srs_resource_manager_helpers.h"
#include "ocudu/ran/srs/srs_bandwidth_configuration.h"
#include <ocudu/support/ocudu_assert.h>
#include <utility>

using namespace ocudu;
using namespace srs_res_mng_details;

std::optional<unsigned> ocudu::srs_res_mng_details::compute_c_srs(unsigned nof_avail_rbs)
{
  // Iterate over Table 6.4.1.4.3-1, TS 38.211, and find the minimum \f$C_{SRS}\f$ value that maximizes \f$m_{SRS,0}\f$
  // under the constraint \f$m_{SRS,0}\f$ <= nof_avail_rbs.

  // As per Table 6.4.1.4.3-1, TS 38.211, the maximum value of \f$C_{SRS}\f$ is 63.
  constexpr unsigned max_non_valid_c_srs = 64;
  // Defines the pair of C_SRS and m_SRS values.
  using pair_c_srs_m_srs                          = std::pair<unsigned, unsigned>;
  std::optional<pair_c_srs_m_srs> candidate_c_srs = std::nullopt;
  for (uint8_t c_srs = 0; c_srs != max_non_valid_c_srs; ++c_srs) {
    // As per Table 6.4.1.4.3-1, TS 38.211, we do not consider frequency hopping.
    constexpr uint8_t b_srs_0    = 0;
    auto              srs_params = srs_configuration_get(c_srs, b_srs_0);

    if (not srs_params.has_value()) {
      ocudu_assertion_failure("C_SRS is not compatible with the current BW configuration");
      return std::nullopt;
    }

    // If there is no candidate C_SRS value, we set the first valid C_SRS value as the candidate.
    if (not candidate_c_srs.has_value()) {
      candidate_c_srs = pair_c_srs_m_srs{c_srs, srs_params.value().m_srs};
    }
    // NOTE: the condition srs_params.value().m_srs > candidate_c_srs->second is used to find the minimum C_SRS value
    // that maximizes m_SRS.
    else if (srs_params.value().m_srs <= nof_avail_rbs and srs_params.value().m_srs > candidate_c_srs->second) {
      candidate_c_srs = pair_c_srs_m_srs{c_srs, srs_params.value().m_srs};
    }
    // If we reach this point, no need to keep looking for a valid C_SRS value.
    if (srs_params.value().m_srs > nof_avail_rbs) {
      break;
    }
  }
  return candidate_c_srs.value().first;
}

unsigned ocudu::srs_res_mng_details::compute_srs_rb_start(unsigned c_srs, unsigned nof_avail_rbs)
{
  // As per Section 6.4.1.4.3, the parameter \f$m_{SRS}\f$ = 0 is an index that, along with \f$C_{SRS}\f$, maps to the
  // bandwidth of the SRS resources.
  constexpr uint8_t                      b_srs_0    = 0;
  const std::optional<srs_configuration> srs_params = srs_configuration_get(c_srs, b_srs_0);
  ocudu_sanity_check(srs_params.has_value() and nof_avail_rbs >= srs_params.value().m_srs,
                     "The SRS configuration is not valid");

  return (nof_avail_rbs - srs_params.value().m_srs) / 2;
}

bool ocudu::srs_res_mng_details::aperiodic_srs_uses_special_slots(const tdd_ul_dl_config_common& tdd_cfg)
{
  return tdd_cfg.pattern1.nof_ul_symbols != 0;
}

bounded_bitset<MAX_NOF_SLOTS_IN_TDD_PERIOD>
ocudu::srs_res_mng_details::get_aperiodic_srs_slots(const tdd_ul_dl_config_common& tdd_cfg)
{
  bounded_bitset<MAX_NOF_SLOTS_IN_TDD_PERIOD> srs_slots(nof_slots_per_tdd_period(tdd_cfg));

  if (aperiodic_srs_uses_special_slots(tdd_cfg)) {
    // The resource generator places the SRS resources in the UL symbols that both special slots share, and the DU
    // checks that a resource fits in them. A special slot without UL symbols cannot hold the SRS.
    srs_slots.set(tdd_cfg.pattern1.nof_dl_slots);
    if (tdd_cfg.pattern2.has_value() and tdd_cfg.pattern2->nof_ul_symbols != 0) {
      srs_slots.set(tdd_cfg.pattern1.dl_ul_tx_period_nof_slots + tdd_cfg.pattern2->nof_dl_slots);
    }
    return srs_slots;
  }

  const std::optional<unsigned> first_ul_slot = find_next_tdd_ul_slot(tdd_cfg);
  ocudu_assert(first_ul_slot.has_value(), "The TDD configuration has no UL slot");
  srs_slots.set(*first_ul_slot);
  return srs_slots;
}
