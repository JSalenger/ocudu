// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "../cu_cp_impl_interface.h"
#include "../du_processor/du_processor.h"
#include "../pdu_session_notify_builder.h"
#include "../up_resource_manager/up_resource_manager_impl.h"
#include "ocudu/cu_cp/ue_task_scheduler.h"
#include "ocudu/support/async/async_task.h"

namespace ocudu::ocucp {

/// \brief Removes the DRBs that the CU-UP has already dropped from the DU, the UE and the UP context of the UE.
///
/// The CU-UP removed the bearers on its own initiative (Bearer Context Modification Required), so no E1AP signalling
/// is needed. The routine releases the DRBs at the DU with a UE Context Modification, removes them from the UE with an
/// RRC Reconfiguration and then updates the UP resource manager. If the UE cannot be reconfigured, the UE is released.
class cu_up_bearer_removal_routine
{
public:
  cu_up_bearer_removal_routine(cu_cp_ue_index_t          ue_index_,
                               const cu_up_removal_plan& plan_,
                               f1ap_ue_context_manager&  f1ap_ue_ctxt_mng_,
                               rrc_ue_interface*         rrc_ue_,
                               cu_cp_rrc_ue_interface&   cu_cp_notifier_,
                               ue_task_scheduler&        task_sched_,
                               up_resource_manager&      up_resource_mng_,
                               ocudulog::basic_logger&   logger_);

  /// Returns true if the DRBs were released at the DU and at the UE.
  void operator()(coro_context<async_task<bool>>& ctx);

  static const char* name() { return "CU-UP Bearer Removal Routine"; }

private:
  bool finalize(bool success);

  const cu_cp_ue_index_t   ue_index;
  const cu_up_removal_plan plan;

  f1ap_ue_context_manager& f1ap_ue_ctxt_mng;
  rrc_ue_interface*        rrc_ue;
  cu_cp_rrc_ue_interface&  cu_cp_notifier;
  ue_task_scheduler&       task_sched;
  up_resource_manager&     up_resource_mng;
  ocudulog::basic_logger&  logger;

  std::vector<drb_id_t>                                     drbs_to_release;
  std::map<pdu_session_id_t, up_pdu_session_context_update> drbs_to_modify;
  std::optional<rrc_meas_cfg>                               initial_meas_cfg;
  f1ap_ue_context_modification_request                      ue_context_mod_request;
  f1ap_ue_context_modification_response                     ue_context_modification_response;
  rrc_reconfiguration_procedure_request                     rrc_reconfig_args;
  rrc_procedure_outcome                                     rrc_reconfig_result = rrc_procedure_outcome::failure;
};

} // namespace ocudu::ocucp
