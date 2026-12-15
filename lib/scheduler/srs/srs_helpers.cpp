// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "srs_helpers.h"
#include "ocudu/ran/srs/srs_bandwidth_configuration.h"
#include "ocudu/ran/srs/srs_configuration_helpers.h"

using namespace ocudu;

srs_info ocudu::make_srs_pdu(rnti_t rnti, const bwp_configuration& ul_bwp_cfg, const srs_config::srs_resource& srs_res)
{
  // The PDU does not carry the periodicity, the offset or the positioning report request, which the caller sets for
  // periodic SRS.

  srs_info pdu;
  pdu.crnti             = rnti;
  pdu.bwp_cfg           = &ul_bwp_cfg;
  pdu.nof_antenna_ports = static_cast<uint8_t>(srs_res.nof_ports);
  pdu.symbols           = get_srs_symbol_range(srs_res, ul_bwp_cfg.cp);
  pdu.nof_repetitions   = srs_res.res_mapping.rept_factor;

  pdu.config_index         = srs_res.freq_hop.c_srs;
  pdu.sequence_id          = srs_res.sequence_id;
  pdu.bw_index             = srs_res.freq_hop.b_srs;
  pdu.tx_comb              = srs_res.tx_comb.size;
  pdu.comb_offset          = srs_res.tx_comb.tx_comb_offset;
  pdu.cyclic_shift         = srs_res.tx_comb.tx_comb_cyclic_shift;
  pdu.freq_position        = srs_res.freq_domain_pos;
  pdu.freq_shift           = srs_res.freq_domain_shift;
  pdu.freq_hopping         = srs_res.freq_hop.b_hop;
  pdu.group_or_seq_hopping = srs_res.grp_or_seq_hop;
  pdu.resource_type        = srs_res.res_type;

  pdu.normalized_channel_iq_matrix_requested = true;

  return pdu;
}

grant_info ocudu::get_srs_grant(const bwp_configuration& ul_bwp_cfg, const srs_config::srs_resource& srs_res)
{
  const std::optional<srs_configuration> srs_bw_cfg =
      srs_configuration_get(srs_res.freq_hop.c_srs, srs_res.freq_hop.b_srs);
  ocudu_assert(srs_bw_cfg.has_value(), "Invalid SRS bandwidth configuration");

  // The grant covers only the RBs of the SRS, so that the SRS symbols do not block the common PUCCH resources at the
  // edges of the UL BWP. As per TS 38.211, Section 6.4.1.4.3, the SRS starts at CRB n_shift if n_shift is not below the
  // BWP start; the RRM places the SRS under this assumption.
  const crb_interval srs_crbs{srs_res.freq_domain_shift, srs_res.freq_domain_shift + srs_bw_cfg->m_srs};
  return {ul_bwp_cfg.scs, get_srs_symbol_range(srs_res, ul_bwp_cfg.cp), srs_crbs};
}
