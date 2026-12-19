// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "cu_up_bearer_removal_routine.h"
#include "pdu_session_routine_helpers.h"
#include "ocudu/adt/format.h"

using namespace ocudu;
using namespace ocudu::ocucp;

cu_up_bearer_removal_routine::cu_up_bearer_removal_routine(cu_cp_ue_index_t          ue_index_,
                                                           const cu_up_removal_plan& plan_,
                                                           f1ap_ue_context_manager&  f1ap_ue_ctxt_mng_,
                                                           rrc_ue_interface*         rrc_ue_,
                                                           cu_cp_rrc_ue_interface&   cu_cp_notifier_,
                                                           ue_task_scheduler&        task_sched_,
                                                           up_resource_manager&      up_resource_mng_,
                                                           ocudulog::basic_logger&   logger_) :
  ue_index(ue_index_),
  plan(plan_),
  f1ap_ue_ctxt_mng(f1ap_ue_ctxt_mng_),
  rrc_ue(rrc_ue_),
  cu_cp_notifier(cu_cp_notifier_),
  task_sched(task_sched_),
  up_resource_mng(up_resource_mng_),
  logger(logger_)
{
}

void cu_up_bearer_removal_routine::operator()(coro_context<async_task<bool>>& ctx)
{
  CORO_BEGIN(ctx);

  logger.debug("ue={}: \"{}\" initialized", ue_index, name());

  if (rrc_ue == nullptr) {
    logger.warning("ue={}: \"{}\" The UE has no RRC context", ue_index, name());
    CORO_EARLY_RETURN(false);
  }

  for (const auto& [psi, drbs] : plan.drbs_to_release) {
    drbs_to_release.insert(drbs_to_release.end(), drbs.begin(), drbs.end());
  }
  if (drbs_to_release.empty()) {
    logger.debug("ue={}: \"{}\" No DRB to release", ue_index, name());
    CORO_EARLY_RETURN(true);
  }

  // Snapshot the measurement config, as the UE-facing measConfig must diff against what the UE holds.
  initial_meas_cfg = rrc_ue->get_meas_config();

  // Release the DRBs at the DU.
  ue_context_mod_request.ue_index                 = ue_index;
  ue_context_mod_request.drbs_to_be_released_list = drbs_to_release;
  CORO_AWAIT_VALUE(ue_context_modification_response,
                   f1ap_ue_ctxt_mng.handle_ue_context_modification_request(ue_context_mod_request));
  if (not ue_context_modification_response.success) {
    logger.warning("ue={}: \"{}\" failed to release the DRBs at the DU", ue_index, name());
    CORO_EARLY_RETURN(finalize(false));
  }
  rrc_ue->update_cell_group_config(ue_context_modification_response.du_to_cu_rrc_info.cell_group_cfg.copy());

  // Remove the DRBs from the UE.
  if (!fill_rrc_reconfig_args(rrc_reconfig_args,
                              {},
                              {},
                              drbs_to_release,
                              ue_context_modification_response.du_to_cu_rrc_info,
                              {},
                              rrc_ue->generate_meas_config(initial_meas_cfg),
                              false,
                              false,
                              std::nullopt,
                              {},
                              std::nullopt,
                              logger)) {
    logger.warning("ue={}: \"{}\" Failed to fill RrcReconfiguration", ue_index, name());
    CORO_EARLY_RETURN(finalize(false));
  }
  CORO_AWAIT_VALUE(rrc_reconfig_result, rrc_ue->handle_rrc_reconfiguration_request(rrc_reconfig_args));
  if (rrc_reconfig_result != rrc_procedure_outcome::success) {
    logger.warning("ue={}: \"{}\" RRC reconfiguration failed", ue_index, name());
    CORO_EARLY_RETURN(finalize(false));
  }

  CORO_RETURN(finalize(true));
}

bool cu_up_bearer_removal_routine::finalize(bool success)
{
  // The CU-UP dropped the bearers, so the UP context follows regardless of the outcome at the DU and the UE.
  up_config_update_result result;
  for (pdu_session_id_t psi : plan.released_sessions) {
    result.pdu_sessions_removed_list.push_back(psi);
  }
  for (const auto& [psi, drbs] : plan.drbs_to_release) {
    if (plan.released_sessions.count(psi) != 0) {
      continue;
    }
    up_pdu_session_context_update update{psi,
                                         up_resource_mng.get_pdu_session_context(psi).type,
                                         up_resource_mng.get_pdu_session_context(psi).ul_ngu_up_tnl_info};
    update.drb_to_remove.assign(drbs.begin(), drbs.end());
    result.pdu_sessions_modified_list.push_back(std::move(update));
  }
  up_resource_mng.apply_config_update(result);

  if (success) {
    logger.debug("ue={}: \"{}\" finalized", ue_index, name());
  } else {
    logger.info("ue={}: \"{}\" failed", ue_index, name());
    // The UE cannot be brought in line with the CU-UP, so release it.
    task_sched.schedule_async_task(
        cu_cp_notifier.handle_ue_context_release({ue_index, {}, ngap_cause_radio_network_t::radio_conn_with_ue_lost}));
  }
  return success;
}
