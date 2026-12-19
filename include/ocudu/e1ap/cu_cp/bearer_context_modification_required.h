// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/ran/cause/e1ap_cause.h"
#include "ocudu/ran/cu_cp_types.h"
#include "ocudu/ran/cu_types.h"
#include "ocudu/ran/qos/qos_flow_id.h"
#include "ocudu/ran/rb_id.h"
#include <vector>

namespace ocudu::ocucp {

/// DRB for which the CU-UP requests the removal of QoS flows (TS 37.483 section 9.2.2.9).
struct e1ap_drb_required_to_modify {
  pdu_session_id_t           pdu_session_id = pdu_session_id_t::invalid;
  drb_id_t                   drb_id         = drb_id_t::invalid;
  std::vector<qos_flow_id_t> qos_flows_to_remove;
  e1ap_cause_t               cause = cause_misc_t::unspecified;
};

/// DRB that the CU-UP requests to remove (TS 37.483 section 9.2.2.9).
struct e1ap_drb_required_to_remove {
  pdu_session_id_t pdu_session_id = pdu_session_id_t::invalid;
  drb_id_t         drb_id         = drb_id_t::invalid;
  e1ap_cause_t     cause          = cause_misc_t::unspecified;
};

/// Content of a Bearer Context Modification Required message that the CU-UP initiated, see TS 37.483 section 8.3.5.
struct e1ap_bearer_context_modification_required {
  cu_cp_ue_index_t                         ue_index = cu_cp_ue_index_t::invalid;
  std::vector<e1ap_drb_required_to_modify> drbs_to_modify;
  std::vector<e1ap_drb_required_to_remove> drbs_to_remove;
  /// PDU sessions that the CU-UP requests to remove completely.
  std::vector<pdu_session_id_t> pdu_sessions_to_remove;
};

} // namespace ocudu::ocucp
