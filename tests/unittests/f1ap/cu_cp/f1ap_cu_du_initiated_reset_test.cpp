// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "f1ap_cu_test_helpers.h"
#include "lib/f1ap/f1ap_common_messages.h"
#include "ocudu/asn1/f1ap/common.h"
#include "ocudu/asn1/f1ap/f1ap.h"
#include "ocudu/asn1/f1ap/f1ap_pdu_contents.h"
#include <algorithm>
#include <gtest/gtest.h>

using namespace ocudu;
using namespace ocucp;

/// Tests the handling of an F1 Reset sent by the gNB-DU, as per TS 38.473, 8.2.1.2.
class f1ap_cu_du_initiated_reset_test : public f1ap_cu_test
{
protected:
  static f1ap_message make_reset(const asn1::f1ap::reset_type_c& reset_type)
  {
    f1ap_message msg;
    msg.pdu.set_init_msg().load_info_obj(ASN1_F1AP_ID_RESET);
    auto& reset                   = msg.pdu.init_msg().value.reset();
    reset->transaction_id         = 7;
    reset->cause.set_misc().value = asn1::f1ap::cause_misc_opts::unspecified;
    reset->reset_type             = reset_type;
    return msg;
  }

  static f1ap_message make_interface_reset()
  {
    asn1::f1ap::reset_type_c type;
    type.set_f1_interface().value = asn1::f1ap::reset_all_opts::reset_all;
    return make_reset(type);
  }

  static f1ap_message make_partial_reset(const std::vector<gnb_du_ue_f1ap_id_t>& du_ue_ids)
  {
    asn1::f1ap::reset_type_c type;
    auto&                    list = type.set_part_of_f1_interface();
    for (gnb_du_ue_f1ap_id_t id : du_ue_ids) {
      asn1::protocol_ie_single_container_s<asn1::f1ap::ue_associated_lc_f1_conn_item_res_o> item;
      item.load_info_obj(ASN1_F1AP_ID_UE_ASSOCIATED_LC_F1_CONN_ITEM);
      item->ue_associated_lc_f1_conn_item().gnb_du_ue_f1ap_id_present = true;
      item->ue_associated_lc_f1_conn_item().gnb_du_ue_f1ap_id         = to_underlying(id);
      list.push_back(item);
    }
    return make_reset(type);
  }

  const asn1::f1ap::reset_ack_s* last_reset_ack() const
  {
    const f1ap_message& msg = f1ap_pdu_notifier.last_f1ap_msg;
    if (msg.pdu.type().value != asn1::f1ap::f1ap_pdu_c::types_opts::successful_outcome or
        msg.pdu.successful_outcome().value.type().value !=
            asn1::f1ap::f1ap_elem_procs_o::successful_outcome_c::types_opts::reset_ack) {
      return nullptr;
    }
    return &msg.pdu.successful_outcome().value.reset_ack();
  }

  bool was_released(cu_cp_ue_index_t ue_index) const
  {
    const auto& released = du_processor_notifier.released_ues;
    return std::find(released.begin(), released.end(), ue_index) != released.end();
  }
};

TEST_F(f1ap_cu_du_initiated_reset_test,
       when_whole_interface_is_reset_then_all_ues_are_released_and_reset_is_acknowledged)
{
  const cu_cp_ue_index_t ue1 = create_ue(int_to_gnb_du_ue_f1ap_id(1)).ue_index;
  const cu_cp_ue_index_t ue2 = create_ue(int_to_gnb_du_ue_f1ap_id(2)).ue_index;

  f1ap->handle_message(make_interface_reset());

  ASSERT_TRUE(was_released(ue1));
  ASSERT_TRUE(was_released(ue2));
  const auto* ack = last_reset_ack();
  ASSERT_NE(ack, nullptr);
  ASSERT_EQ((*ack)->transaction_id, 7U);
  ASSERT_FALSE((*ack)->ue_associated_lc_f1_conn_list_res_ack_present);
}

TEST_F(f1ap_cu_du_initiated_reset_test, when_no_ue_exists_then_whole_interface_reset_is_still_acknowledged)
{
  f1ap->handle_message(make_interface_reset());

  ASSERT_NE(last_reset_ack(), nullptr);
  ASSERT_TRUE(du_processor_notifier.released_ues.empty());
}

TEST_F(f1ap_cu_du_initiated_reset_test, when_ue_is_listed_then_only_that_ue_is_released_and_the_list_is_echoed)
{
  const cu_cp_ue_index_t ue1 = create_ue(int_to_gnb_du_ue_f1ap_id(1)).ue_index;
  const cu_cp_ue_index_t ue2 = create_ue(int_to_gnb_du_ue_f1ap_id(2)).ue_index;

  f1ap->handle_message(make_partial_reset({int_to_gnb_du_ue_f1ap_id(2)}));

  ASSERT_TRUE(was_released(ue2));
  ASSERT_FALSE(was_released(ue1));
  const auto* ack = last_reset_ack();
  ASSERT_NE(ack, nullptr);
  ASSERT_TRUE((*ack)->ue_associated_lc_f1_conn_list_res_ack_present);
  ASSERT_EQ((*ack)->ue_associated_lc_f1_conn_list_res_ack.size(), 1U);
  ASSERT_EQ((*ack)->ue_associated_lc_f1_conn_list_res_ack[0].value().ue_associated_lc_f1_conn_item().gnb_du_ue_f1ap_id,
            2U);
}

TEST_F(f1ap_cu_du_initiated_reset_test, when_connection_is_unknown_then_it_is_acknowledged_and_no_ue_is_released)
{
  const cu_cp_ue_index_t ue1 = create_ue(int_to_gnb_du_ue_f1ap_id(1)).ue_index;

  f1ap->handle_message(make_partial_reset({int_to_gnb_du_ue_f1ap_id(99)}));

  ASSERT_FALSE(was_released(ue1));
  const auto* ack = last_reset_ack();
  ASSERT_NE(ack, nullptr);
  ASSERT_EQ((*ack)->ue_associated_lc_f1_conn_list_res_ack.size(), 1U);
}

TEST_F(f1ap_cu_du_initiated_reset_test, when_reset_type_is_unsupported_then_error_indication_is_sent)
{
  asn1::f1ap::reset_type_c type;
  type.set_choice_ext();
  f1ap->handle_message(make_reset(type));

  const f1ap_message& msg = f1ap_pdu_notifier.last_f1ap_msg;
  ASSERT_EQ(msg.pdu.type().value, asn1::f1ap::f1ap_pdu_c::types_opts::init_msg);
  ASSERT_EQ(msg.pdu.init_msg().value.type().value, asn1::f1ap::f1ap_elem_procs_o::init_msg_c::types_opts::error_ind);
}

TEST_F(f1ap_cu_du_initiated_reset_test, when_error_indication_is_received_then_it_is_not_answered)
{
  f1ap_message msg             = generate_error_indication(3, int_to_gnb_du_ue_f1ap_id(1), std::nullopt, std::nullopt);
  const auto   type_before = f1ap_pdu_notifier.last_f1ap_msg.pdu.type().value;
  f1ap->handle_message(msg);

  // No response is sent, so the last message sent is unchanged.
  EXPECT_EQ(f1ap_pdu_notifier.last_f1ap_msg.pdu.type().value, type_before);
  EXPECT_TRUE(du_processor_notifier.released_ues.empty());
}
