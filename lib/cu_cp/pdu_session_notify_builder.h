// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/cu_cp/up_context.h"
#include "ocudu/e1ap/cu_cp/bearer_context_modification_required.h"
#include "ocudu/f1ap/cu_cp/f1ap_cu_ue_context_update.h"
#include "ocudu/ngap/ngap_pdu_session_notify.h"
#include <algorithm>
#include <map>
#include <set>

namespace ocudu::ocucp {

/// Bearers and QoS flows that disappear when the CU-UP requested removals are applied to a UP context.
struct cu_up_removal_plan {
  /// PDU sessions that are gone, either removed on request or because all their DRBs are removed.
  std::set<pdu_session_id_t> released_sessions;
  /// DRBs that have to be released, per PDU session. Includes the DRBs of released PDU sessions.
  std::map<pdu_session_id_t, std::set<drb_id_t>> drbs_to_release;
  /// QoS flows that the CU-UP can no longer serve, per PDU session.
  std::map<pdu_session_id_t, std::set<qos_flow_id_t>> released_flows;
  /// QoS flows that are removed from a DRB that stays, per PDU session and DRB.
  std::map<pdu_session_id_t, std::map<drb_id_t, std::set<qos_flow_id_t>>> flows_to_unmap;
};

/// \brief Works out what the removals that the CU-UP requested change in the UP context.
///
/// A DRB is released when the CU-UP removes it or when all its QoS flows are removed. A PDU session that loses all its
/// DRBs, or that the CU-UP asks to remove, is released with all its DRBs. A QoS flow that the CU-UP removes from a DRB
/// that keeps other QoS flows is only reported in \c released_flows. DRBs and PDU sessions that the UP context does not
/// know are ignored.
inline cu_up_removal_plan plan_cu_up_removal(const up_context&                                up_ctx,
                                             const e1ap_bearer_context_modification_required& required)
{
  cu_up_removal_plan plan;

  auto find_drb = [&up_ctx](pdu_session_id_t psi, drb_id_t drb_id) -> const up_drb_context* {
    auto session = up_ctx.pdu_sessions.find(psi);
    if (session == up_ctx.pdu_sessions.end()) {
      return nullptr;
    }
    auto drb = session->second.drbs.find(drb_id);
    return drb == session->second.drbs.end() ? nullptr : &drb->second;
  };

  for (pdu_session_id_t psi : required.pdu_sessions_to_remove) {
    if (up_ctx.pdu_sessions.count(psi) != 0) {
      plan.released_sessions.insert(psi);
    }
  }

  for (const auto& drb : required.drbs_to_remove) {
    if (const up_drb_context* drb_ctx = find_drb(drb.pdu_session_id, drb.drb_id)) {
      plan.drbs_to_release[drb.pdu_session_id].insert(drb.drb_id);
      for (const auto& flow : drb_ctx->qos_flows) {
        plan.released_flows[drb.pdu_session_id].insert(flow.first);
      }
    }
  }

  for (const auto& drb : required.drbs_to_modify) {
    const up_drb_context* drb_ctx = find_drb(drb.pdu_session_id, drb.drb_id);
    if (drb_ctx == nullptr) {
      continue;
    }
    std::set<qos_flow_id_t> removed;
    for (qos_flow_id_t qfi : drb.qos_flows_to_remove) {
      if (drb_ctx->qos_flows.count(qfi) != 0) {
        removed.insert(qfi);
      }
    }
    plan.released_flows[drb.pdu_session_id].insert(removed.begin(), removed.end());
    if (removed.empty()) {
      continue;
    }
    if (removed.size() == drb_ctx->qos_flows.size()) {
      plan.drbs_to_release[drb.pdu_session_id].insert(drb.drb_id);
    } else {
      plan.flows_to_unmap[drb.pdu_session_id][drb.drb_id].insert(removed.begin(), removed.end());
    }
  }

  // A PDU session without any remaining DRB is gone.
  for (const auto& [psi, drbs] : plan.drbs_to_release) {
    if (drbs.size() == up_ctx.pdu_sessions.at(psi).drbs.size()) {
      plan.released_sessions.insert(psi);
    }
  }

  // All the DRBs of a released PDU session go with it.
  for (pdu_session_id_t psi : plan.released_sessions) {
    for (const auto& drb : up_ctx.pdu_sessions.at(psi).drbs) {
      plan.drbs_to_release[psi].insert(drb.first);
    }
  }

  // A DRB that is released needs no QoS flow unmapping.
  for (auto session = plan.flows_to_unmap.begin(); session != plan.flows_to_unmap.end();) {
    for (auto drb = session->second.begin(); drb != session->second.end();) {
      auto released = plan.drbs_to_release.find(session->first);
      if (released != plan.drbs_to_release.end() and released->second.count(drb->first) != 0) {
        drb = session->second.erase(drb);
      } else {
        ++drb;
      }
    }
    session = session->second.empty() ? plan.flows_to_unmap.erase(session) : std::next(session);
  }
  return plan;
}

/// \brief Maps the removals that the CU-UP requested to the content of a PDU Session Resource Notify message.
///
/// A released PDU session is reported as released. For the other PDU sessions, the released QoS flows are reported.
///
/// \param[in] up_ctx UP context of the UE.
/// \param[in] required Removals that the CU-UP requested.
/// \param[in] cause Cause that is reported to the AMF.
inline ngap_pdu_session_resource_notify
build_pdu_session_resource_notify(const up_context&                                up_ctx,
                                  const e1ap_bearer_context_modification_required& required,
                                  ngap_cause_t                                     cause)
{
  const cu_up_removal_plan plan = plan_cu_up_removal(up_ctx, required);

  ngap_pdu_session_resource_notify notify;
  notify.ue_index = required.ue_index;

  for (pdu_session_id_t psi : plan.released_sessions) {
    notify.released_items.push_back({psi, cause});
  }
  for (const auto& [psi, flows] : plan.released_flows) {
    if (plan.released_sessions.count(psi) != 0 or flows.empty()) {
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

/// \brief Maps the QoS notification that the DU reported for DRBs to the content of a PDU Session Resource Notify.
///
/// Every QoS flow that a notified DRB carries is reported as fulfilled or not fulfilled. DRBs that the UP context does
/// not know are ignored.
inline ngap_pdu_session_resource_notify build_qos_flow_notify(const up_context&      up_ctx,
                                                              const f1ap_drb_notify& drb_notify)
{
  ngap_pdu_session_resource_notify notify;
  notify.ue_index = drb_notify.ue_index;

  std::map<pdu_session_id_t, ngap_pdu_session_res_notify_item> items;
  for (const auto& drb : drb_notify.drbs) {
    auto drb_session = up_ctx.drb_map.find(drb.drb_id);
    if (drb_session == up_ctx.drb_map.end()) {
      continue;
    }
    auto session = up_ctx.pdu_sessions.find(drb_session->second);
    if (session == up_ctx.pdu_sessions.end()) {
      continue;
    }
    auto drb_ctx = session->second.drbs.find(drb.drb_id);
    if (drb_ctx == session->second.drbs.end()) {
      continue;
    }
    auto& item          = items[session->first];
    item.pdu_session_id = session->first;
    for (const auto& flow : drb_ctx->second.qos_flows) {
      item.notified_qos_flows.push_back({flow.first, drb.fulfilled});
    }
  }
  for (auto& [psi, item] : items) {
    if (not item.notified_qos_flows.empty()) {
      notify.notify_items.push_back(std::move(item));
    }
  }
  return notify;
}

} // namespace ocudu::ocucp
