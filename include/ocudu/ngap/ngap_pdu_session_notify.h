// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/ran/cause/ngap_cause.h"
#include "ocudu/ran/cu_cp_types.h"
#include "ocudu/ran/qos/qos_flow_id.h"
#include <vector>

namespace ocudu::ocucp {

/// QoS flow that the NG-RAN released on its own initiative.
struct ngap_qos_flow_released_item {
  qos_flow_id_t qos_flow_id = qos_flow_id_t::invalid;
  ngap_cause_t  cause;
};

/// GBR QoS flow whose QoS target is not fulfilled anymore, or fulfilled again.
struct ngap_qos_flow_notify_item {
  qos_flow_id_t qos_flow_id = qos_flow_id_t::invalid;
  bool          fulfilled   = false;
};

/// QoS flows of one PDU session that the NG-RAN released or notifies about, while the PDU session stays established.
struct ngap_pdu_session_res_notify_item {
  pdu_session_id_t                         pdu_session_id = pdu_session_id_t::invalid;
  std::vector<ngap_qos_flow_released_item> released_qos_flows;
  std::vector<ngap_qos_flow_notify_item>   notified_qos_flows;
};

/// PDU session whose resources the NG-RAN released entirely.
struct ngap_pdu_session_res_released_notify_item {
  pdu_session_id_t pdu_session_id = pdu_session_id_t::invalid;
  ngap_cause_t     cause;
};

/// Content of a PDU Session Resource Notify message, see TS 38.413 section 9.2.1.5.
struct ngap_pdu_session_resource_notify {
  cu_cp_ue_index_t                                       ue_index = cu_cp_ue_index_t::invalid;
  std::vector<ngap_pdu_session_res_notify_item>          notify_items;
  std::vector<ngap_pdu_session_res_released_notify_item> released_items;
};

} // namespace ocudu::ocucp
