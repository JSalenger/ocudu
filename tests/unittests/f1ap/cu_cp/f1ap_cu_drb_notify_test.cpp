// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "f1ap_cu_test_helpers.h"
#include "tests/test_doubles/f1ap/f1ap_test_messages.h"
#include "ocudu/asn1/f1ap/common.h"
#include "ocudu/asn1/f1ap/f1ap_pdu_contents.h"
#include <gtest/gtest.h>

using namespace ocudu;
using namespace ocucp;
using namespace asn1::f1ap;

namespace {

/// Generates a F1AP Notify with one item per pair of DRB ID and fulfilled flag.
f1ap_message generate_notify(gnb_cu_ue_f1ap_id_t                          cu_ue_id,
                             gnb_du_ue_f1ap_id_t                          du_ue_id,
                             const std::vector<std::pair<uint8_t, bool>>& drbs)
{
  f1ap_message msg;
  msg.pdu.set_init_msg();
  msg.pdu.init_msg().load_info_obj(ASN1_F1AP_ID_NOTIFY);
  auto& notify              = msg.pdu.init_msg().value.notify();
  notify->gnb_cu_ue_f1ap_id = to_underlying(cu_ue_id);
  notify->gnb_du_ue_f1ap_id = to_underlying(du_ue_id);
  for (const auto& [drb_id, fulfilled] : drbs) {
    notify->drb_notify_list.push_back({});
    auto& item       = notify->drb_notify_list.back()->drb_notify_item();
    item.drb_id      = drb_id;
    item.notif_cause = fulfilled ? notif_cause_opts::fulfilled : notif_cause_opts::not_fulfilled;
  }
  return msg;
}

} // namespace

TEST_F(f1ap_cu_test, when_notify_for_known_ue_is_received_then_drb_qos_state_is_forwarded)
{
  f1ap->handle_message(test_helpers::generate_init_ul_rrc_message_transfer(int_to_gnb_du_ue_f1ap_id(41255)));
  ASSERT_EQ(f1ap->get_nof_ues(), 1);
  // The CU UE ID that the F1AP allocated is in the DL RRC message that rejects or accepts the UE; use the first ID.
  const gnb_cu_ue_f1ap_id_t cu_ue_id = int_to_gnb_cu_ue_f1ap_id(0);

  f1ap->handle_message(generate_notify(cu_ue_id, int_to_gnb_du_ue_f1ap_id(41255), {{1, false}, {2, true}}));

  ASSERT_TRUE(du_processor_notifier.last_drb_notify_msg.has_value());
  const f1ap_drb_notify& notify = du_processor_notifier.last_drb_notify_msg.value();
  ASSERT_EQ(notify.drbs.size(), 2);
  EXPECT_EQ(notify.drbs[0].drb_id, uint_to_drb_id(1));
  EXPECT_FALSE(notify.drbs[0].fulfilled);
  EXPECT_EQ(notify.drbs[1].drb_id, uint_to_drb_id(2));
  EXPECT_TRUE(notify.drbs[1].fulfilled);
}

TEST_F(f1ap_cu_test, when_notify_for_unknown_ue_is_received_then_it_is_dropped)
{
  f1ap->handle_message(test_helpers::generate_init_ul_rrc_message_transfer(int_to_gnb_du_ue_f1ap_id(41255)));

  f1ap->handle_message(generate_notify(int_to_gnb_cu_ue_f1ap_id(77), int_to_gnb_du_ue_f1ap_id(41255), {{1, false}}));

  EXPECT_FALSE(du_processor_notifier.last_drb_notify_msg.has_value());
}

TEST_F(f1ap_cu_test, when_notify_has_no_valid_drb_then_it_is_dropped)
{
  f1ap->handle_message(test_helpers::generate_init_ul_rrc_message_transfer(int_to_gnb_du_ue_f1ap_id(41255)));

  f1ap->handle_message(
      generate_notify(int_to_gnb_cu_ue_f1ap_id(0), int_to_gnb_du_ue_f1ap_id(41255), {{0, false}, {33, false}}));

  EXPECT_FALSE(du_processor_notifier.last_drb_notify_msg.has_value());
}
