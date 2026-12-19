// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/cu_cp/up_context.h"
#include "ocudu/e1ap/cu_cp/bearer_context_modification_required.h"
#include "ocudu/ngap/ngap_pdu_session_notify.h"
#include <algorithm>
#include <map>
#include <set>

namespace ocudu::ocucp {

/// \brief Maps the removals that the CU-UP requested to the content of a PDU Session Resource Notify message.
///
/// A PDU session that loses all its DRBs, or that the CU-UP asks to remove, is reported as released. Otherwise, the
/// QoS flows of the removed DRBs and the QoS flows that the CU-UP asks to remove are reported as released QoS flows.
/// DRBs and PDU sessions that the UP context does not know are ignored.
///
/// \param[in] up_ctx UP context of the UE.
/// \param[in] required Removals that the CU-UP requested.
/// \param[in] cause Cause that is reported to the AMF.
inline ngap_pdu_session_resource_notify
build_pdu_session_resource_notify(const up_context&                                up_ctx,
                                  const e1ap_bearer_context_modification_required& required,
                                  ngap_cause_t                                     cause)
{
  ngap_pdu_session_resource_notify notify;
  notify.ue_index = required.ue_index;

  std::set<pdu_session_id_t>                          released_sessions;
  std::map<pdu_session_id_t, std::set<drb_id_t>>      removed_drbs;
  std::map<pdu_session_id_t, std::set<qos_flow_id_t>> removed_flows;

  for (pdu_session_id_t psi : required.pdu_sessions_to_remove) {
    if (up_ctx.pdu_sessions.count(psi) != 0) {
      released_sessions.insert(psi);
    }
  }

  for (const auto& drb : required.drbs_to_remove) {
    auto session = up_ctx.pdu_sessions.find(drb.pdu_session_id);
    if (session == up_ctx.pdu_sessions.end()) {
      continue;
    }
    auto drb_ctx = session->second.drbs.find(drb.drb_id);
    if (drb_ctx == session->second.drbs.end()) {
      continue;
    }
    removed_drbs[drb.pdu_session_id].insert(drb.drb_id);
    for (const auto& flow : drb_ctx->second.qos_flows) {
      removed_flows[drb.pdu_session_id].insert(flow.first);
    }
  }

  for (const auto& drb : required.drbs_to_modify) {
    auto session = up_ctx.pdu_sessions.find(drb.pdu_session_id);
    if (session == up_ctx.pdu_sessions.end()) {
      continue;
    }
    auto drb_ctx = session->second.drbs.find(drb.drb_id);
    if (drb_ctx == session->second.drbs.end()) {
      continue;
    }
    for (qos_flow_id_t qfi : drb.qos_flows_to_remove) {
      if (drb_ctx->second.qos_flows.count(qfi) != 0) {
        removed_flows[drb.pdu_session_id].insert(qfi);
      }
    }
  }

  // A PDU session without any remaining DRB is gone.
  for (const auto& [psi, drbs] : removed_drbs) {
    if (drbs.size() == up_ctx.pdu_sessions.at(psi).drbs.size()) {
      released_sessions.insert(psi);
    }
  }

  for (pdu_session_id_t psi : released_sessions) {
    notify.released_items.push_back({psi, cause});
  }
  for (const auto& [psi, flows] : removed_flows) {
    if (released_sessions.count(psi) != 0) {
      continue;
    }
    ngap_pdu_session_res_notify_item item;
    item.pdu_session_id = psi;
    for (qos_flow_id_t qfi : flows) {
      item.released_qos_flows.push_back({qfi, cause});
    }
    notify.notify_items.push_back(std::move(item));
  }
  return notify;
}

} // namespace ocudu::ocucp
