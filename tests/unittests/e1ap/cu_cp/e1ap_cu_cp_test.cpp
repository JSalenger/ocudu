// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "../common/test_helpers.h"
#include "e1ap_cu_cp_test_helpers.h"
#include "ocudu/adt/format.h"
#include "ocudu/ran/cu_cp_types.h"
#include "ocudu/support/async/async_test_utils.h"
#include <gtest/gtest.h>

using namespace ocudu;
using namespace ocucp;
using namespace asn1::e1ap;

//////////////////////////////////////////////////////////////////////////////////////
/* Handling of unsupported messages                                                 */
//////////////////////////////////////////////////////////////////////////////////////

TEST_F(e1ap_cu_cp_test, when_unsupported_init_msg_received_then_message_ignored)
{
  // Set last message of PDU notifier to successful outcome
  e1ap_pdu_notifier.last_e1ap_msg.pdu.set_init_msg();

  // Generate unupported E1AP PDU
  e1ap_message unsupported_msg = {};
  unsupported_msg.pdu.set_init_msg();

  e1ap->handle_message(unsupported_msg);

  // Check that PDU has not been forwarded (last PDU is still init_msg)
  ASSERT_EQ(e1ap_pdu_notifier.last_e1ap_msg.pdu.type(), asn1::e1ap::e1ap_pdu_c::types_opts::options::init_msg);
}

TEST_F(e1ap_cu_cp_test, when_unsupported_successful_outcome_received_then_message_ignored)
{
  // Set last message of PDU notifier to init_msg
  e1ap_pdu_notifier.last_e1ap_msg.pdu.set_init_msg();

  // Generate unupported E1AP PDU
  e1ap_message unsupported_msg = {};
  unsupported_msg.pdu.set_successful_outcome();

  e1ap->handle_message(unsupported_msg);

  // Check that PDU has not been forwarded (last PDU is still init_msg)
  ASSERT_EQ(e1ap_pdu_notifier.last_e1ap_msg.pdu.type(), asn1::e1ap::e1ap_pdu_c::types_opts::options::init_msg);
}

TEST_F(e1ap_cu_cp_test, when_unsupported_unsuccessful_outcome_received_then_message_ignored)
{
  // Set last message of PDU notifier to init_msg
  e1ap_pdu_notifier.last_e1ap_msg.pdu.set_init_msg();

  // Generate unupported E1AP PDU
  e1ap_message unsupported_msg = {};
  unsupported_msg.pdu.set_unsuccessful_outcome();

  e1ap->handle_message(unsupported_msg);

  // Check that PDU has not been forwarded (last PDU is still init_msg)
  ASSERT_EQ(e1ap_pdu_notifier.last_e1ap_msg.pdu.type(), asn1::e1ap::e1ap_pdu_c::types_opts::options::init_msg);
}

//////////////////////////////////////////////////////////////////////////////////////
/* Bearer Context Release Request                                                   */
//////////////////////////////////////////////////////////////////////////////////////

TEST_F(e1ap_cu_cp_test, when_valid_bearer_context_release_request_received_then_message_is_forwarded_to_cu_cp)
{
  // Test Preamble.
  auto& ue = create_ue();

  // Generate Bearer Context Release Request.
  e1ap_message bearer_context_release_request =
      generate_bearer_context_release_request(ue.cu_cp_ue_e1ap_id.value(), ue.cu_up_ue_e1ap_id.value());

  e1ap->handle_message(bearer_context_release_request);

  // Check that PDU has been forwarded to CU-CP
  ASSERT_TRUE(cu_cp_notifier.last_release_request.ue_index == ue.ue_index);
}

//////////////////////////////////////////////////////////////////////////////////////
/* Inactivity Notification                                                          */
//////////////////////////////////////////////////////////////////////////////////////

TEST_F(e1ap_cu_cp_test, when_valid_inactivity_message_received_then_message_is_forwarded_to_cu_cp)
{
  // Test Preamble.
  auto& ue = create_ue();

  // Generate Bearer Context Inactivity Notification with UE activity level
  e1ap_message inactivity_notification = generate_bearer_context_inactivity_notification_with_ue_level(
      ue.cu_cp_ue_e1ap_id.value(), ue.cu_up_ue_e1ap_id.value());

  e1ap->handle_message(inactivity_notification);

  // Check that PDU has been forwarded to CU-CP
  ASSERT_TRUE(cu_cp_notifier.last_msg.ue_inactive);
}

TEST_F(e1ap_cu_cp_test, when_invalid_inactivity_message_received_then_message_is_not_forwarded_to_cu_cp)
{
  // Test Preamble.
  auto& ue = create_ue();

  // Generate Invalid Bearer Context Inactivity Notification
  e1ap_message inactivity_notification =
      generate_invalid_bearer_context_inactivity_notification(ue.cu_cp_ue_e1ap_id.value(), ue.cu_up_ue_e1ap_id.value());

  e1ap->handle_message(inactivity_notification);

  // Check that PDU has not been forwarded to CU-CP
  ASSERT_FALSE(cu_cp_notifier.last_msg.ue_inactive);
}

//////////////////////////////////////////////////////////////////////////////////////
/* Bearer Context Modification Required                                             */
//////////////////////////////////////////////////////////////////////////////////////

namespace {

e1ap_message generate_bearer_context_mod_required(gnb_cu_cp_ue_e1ap_id_t cu_cp_ue_e1ap_id,
                                                  gnb_cu_up_ue_e1ap_id_t cu_up_ue_e1ap_id)
{
  e1ap_message msg;
  msg.pdu.set_init_msg();
  msg.pdu.init_msg().load_info_obj(ASN1_E1AP_ID_BEARER_CONTEXT_MOD_REQUIRED);
  auto& required                 = msg.pdu.init_msg().value.bearer_context_mod_required();
  required->gnb_cu_cp_ue_e1ap_id = to_underlying(cu_cp_ue_e1ap_id);
  required->gnb_cu_up_ue_e1ap_id = to_underlying(cu_up_ue_e1ap_id);
  required->sys_bearer_context_mod_required.set_ng_ran_bearer_context_mod_required();

  auto& ng_ran = required->sys_bearer_context_mod_required.ng_ran_bearer_context_mod_required();

  // PDU session 1: DRB 2 is removed and DRB 1 loses QoS flow 4.
  ng_ran.pdu_session_res_required_to_modify_list_present = true;
  pdu_session_res_required_to_modify_item_s session;
  session.pdu_session_id = 1;
  drb_required_to_rem_item_ng_ran_s removed_drb;
  removed_drb.drb_id                          = 2;
  removed_drb.cause.set_radio_network().value = cause_radio_network_opts::unspecified;
  session.drb_required_to_rem_list_ng_ran.push_back(removed_drb);
  drb_required_to_modify_item_ng_ran_s modified_drb;
  modified_drb.drb_id = 1;
  qos_flow_item_s flow;
  flow.qos_flow_id = 4;
  modified_drb.flow_to_rem.push_back(flow);
  modified_drb.cause_present                   = true;
  modified_drb.cause.set_radio_network().value = cause_radio_network_opts::unspecified;
  session.drb_required_to_modify_list_ng_ran.push_back(modified_drb);
  ng_ran.pdu_session_res_required_to_modify_list.push_back(session);

  // PDU session 3 is removed.
  ng_ran.pdu_session_res_to_rem_list_present = true;
  pdu_session_res_to_rem_item_s removed_session;
  removed_session.pdu_session_id = 3;
  ng_ran.pdu_session_res_to_rem_list.push_back(removed_session);
  return msg;
}

} // namespace

TEST_F(e1ap_cu_cp_test, when_bearer_context_modification_required_received_then_it_is_forwarded_and_confirmed)
{
  auto& ue = create_ue();

  e1ap->handle_message(generate_bearer_context_mod_required(ue.cu_cp_ue_e1ap_id.value(), ue.cu_up_ue_e1ap_id.value()));
  ctrl_worker.run_pending_tasks();

  // The CU-CP receives the removals.
  ASSERT_TRUE(cu_cp_notifier.last_mod_required.has_value());
  const auto& required = cu_cp_notifier.last_mod_required.value();
  EXPECT_EQ(required.ue_index, ue.ue_index);
  ASSERT_EQ(required.drbs_to_remove.size(), 1);
  EXPECT_EQ(required.drbs_to_remove[0].pdu_session_id, uint_to_pdu_session_id(1));
  EXPECT_EQ(required.drbs_to_remove[0].drb_id, uint_to_drb_id(2));
  ASSERT_EQ(required.drbs_to_modify.size(), 1);
  EXPECT_EQ(required.drbs_to_modify[0].drb_id, uint_to_drb_id(1));
  ASSERT_EQ(required.drbs_to_modify[0].qos_flows_to_remove.size(), 1);
  EXPECT_EQ(required.drbs_to_modify[0].qos_flows_to_remove[0], uint_to_qos_flow_id(4));
  ASSERT_EQ(required.pdu_sessions_to_remove.size(), 1);
  EXPECT_EQ(required.pdu_sessions_to_remove[0], uint_to_pdu_session_id(3));

  // The CU-UP gets a confirmation for the same UE.
  ASSERT_EQ(e1ap_pdu_notifier.last_e1ap_msg.pdu.type().value, asn1::e1ap::e1ap_pdu_c::types_opts::successful_outcome);
  ASSERT_EQ(e1ap_pdu_notifier.last_e1ap_msg.pdu.successful_outcome().value.type(),
            asn1::e1ap::e1ap_elem_procs_o::successful_outcome_c::types_opts::bearer_context_mod_confirm);
  const auto& confirm = e1ap_pdu_notifier.last_e1ap_msg.pdu.successful_outcome().value.bearer_context_mod_confirm();
  EXPECT_EQ(confirm->gnb_cu_cp_ue_e1ap_id, to_underlying(ue.cu_cp_ue_e1ap_id.value()));
  EXPECT_EQ(confirm->gnb_cu_up_ue_e1ap_id, to_underlying(ue.cu_up_ue_e1ap_id.value()));
}

TEST_F(e1ap_cu_cp_test, when_bearer_context_modification_required_has_unknown_ue_then_it_is_dropped)
{
  auto& ue = create_ue();

  e1ap->handle_message(generate_bearer_context_mod_required(
      int_to_gnb_cu_cp_ue_e1ap_id(to_underlying(ue.cu_cp_ue_e1ap_id.value()) + 100), ue.cu_up_ue_e1ap_id.value()));
  ctrl_worker.run_pending_tasks();

  EXPECT_FALSE(cu_cp_notifier.last_mod_required.has_value());
}
