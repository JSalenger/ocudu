// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "lib/ngap/ngap_asn1_converters.h"
#include "ngap_test_helpers.h"
#include "ocudu/asn1/ngap/common.h"
#include "ocudu/asn1/ngap/ngap_pdu_contents.h"
#include <gtest/gtest.h>

using namespace ocudu;
using namespace ocucp;

/// Tests the handling of an NG Reset sent by the AMF, as per TS 38.413, 8.7.4.2.2.
class ngap_amf_initiated_reset_test : public ngap_test
{
protected:
  ngap_amf_initiated_reset_test() { report_fatal_error_if_not(run_ng_setup(), "NG Setup failed"); }

  /// Creates a UE for which the AMF already assigned an AMF UE NGAP ID.
  cu_cp_ue_index_t create_ue_with_amf_ue_id()
  {
    cu_cp_ue_index_t ue_index = create_ue(to_rnti(next_rnti++));
    run_dl_nas_transport(ue_index);
    return ue_index;
  }

  static ngap_message generate_ng_reset()
  {
    ngap_message msg;
    msg.pdu.set_init_msg().load_info_obj(ASN1_NGAP_ID_NG_RESET);
    msg.pdu.init_msg().value.ng_reset()->cause = cause_to_asn1(ngap_cause_t{ngap_cause_radio_network_t::unspecified});
    return msg;
  }

  static ngap_message generate_ng_interface_reset()
  {
    ngap_message msg                                                   = generate_ng_reset();
    msg.pdu.init_msg().value.ng_reset()->reset_type.set_ng_interface() = asn1::ngap::reset_all_opts::reset_all;
    return msg;
  }

  static ngap_message
  generate_part_of_ng_interface_reset(const std::vector<asn1::ngap::ue_associated_lc_ng_conn_item_s>& items)
  {
    ngap_message msg  = generate_ng_reset();
    auto&        list = msg.pdu.init_msg().value.ng_reset()->reset_type.set_part_of_ng_interface();
    for (const auto& item : items) {
      list.push_back(item);
    }
    return msg;
  }

  static asn1::ngap::ue_associated_lc_ng_conn_item_s make_item(std::optional<ran_ue_id_t> ran_ue_id,
                                                               std::optional<amf_ue_id_t> amf_ue_id)
  {
    asn1::ngap::ue_associated_lc_ng_conn_item_s item;
    if (ran_ue_id.has_value()) {
      item.ran_ue_ngap_id_present = true;
      item.ran_ue_ngap_id         = to_underlying(*ran_ue_id);
    }
    if (amf_ue_id.has_value()) {
      item.amf_ue_ngap_id_present = true;
      item.amf_ue_ngap_id         = to_underlying(*amf_ue_id);
    }
    return item;
  }

  /// Returns the NG Reset Acknowledge that was sent last, or nullptr if the last message is not one.
  const asn1::ngap::ng_reset_ack_s* last_reset_ack() const
  {
    const ngap_message& msg = n2_gw.last_ngap_msgs.back();
    if (msg.pdu.type().value != asn1::ngap::ngap_pdu_c::types_opts::successful_outcome or
        msg.pdu.successful_outcome().value.type().value !=
            asn1::ngap::ngap_elem_procs_o::successful_outcome_c::types_opts::ng_reset_ack) {
      return nullptr;
    }
    return &msg.pdu.successful_outcome().value.ng_reset_ack();
  }

  /// Whether the last UE release command of the CU-CP was for this UE.
  bool was_ue_release_requested(cu_cp_ue_index_t ue_index) const
  {
    return cu_cp_notifier.last_command.ue_index == ue_index;
  }

  unsigned next_rnti = 0x4601;
};

TEST_F(ngap_amf_initiated_reset_test,
       when_whole_ng_interface_is_reset_then_all_ues_are_released_and_reset_is_acknowledged)
{
  create_ue_with_amf_ue_id();
  create_ue_with_amf_ue_id();
  ASSERT_EQ(ngap->get_nof_ues(), 2U);

  ngap->handle_message(generate_ng_interface_reset());

  ASSERT_EQ(ngap->get_nof_ues(), 0U);
  const auto* ack = last_reset_ack();
  ASSERT_NE(ack, nullptr);
  ASSERT_FALSE((*ack)->ue_associated_lc_ng_conn_list_present);
}

TEST_F(ngap_amf_initiated_reset_test, when_no_ue_exists_then_whole_interface_reset_is_still_acknowledged)
{
  ngap->handle_message(generate_ng_interface_reset());

  ASSERT_NE(last_reset_ack(), nullptr);
}

TEST_F(ngap_amf_initiated_reset_test, when_ue_is_selected_by_ran_ue_id_then_only_that_ue_is_released)
{
  cu_cp_ue_index_t ue1 = create_ue_with_amf_ue_id();
  cu_cp_ue_index_t ue2 = create_ue_with_amf_ue_id();
  const test_ue&   t1  = test_ues.at(ue1);

  ngap->handle_message(generate_part_of_ng_interface_reset({make_item(t1.ran_ue_id, std::nullopt)}));

  ASSERT_EQ(ngap->get_nof_ues(), 1U);
  ASSERT_TRUE(was_ue_release_requested(ue1));
  ASSERT_FALSE(was_ue_release_requested(ue2));

  // The acknowledge echoes the logical connection list received.
  const auto* ack = last_reset_ack();
  ASSERT_NE(ack, nullptr);
  ASSERT_TRUE((*ack)->ue_associated_lc_ng_conn_list_present);
  ASSERT_EQ((*ack)->ue_associated_lc_ng_conn_list.size(), 1U);
  ASSERT_EQ((*ack)->ue_associated_lc_ng_conn_list[0].ran_ue_ngap_id, to_underlying(*t1.ran_ue_id));
  ASSERT_FALSE((*ack)->ue_associated_lc_ng_conn_list[0].amf_ue_ngap_id_present);
}

TEST_F(ngap_amf_initiated_reset_test, when_ue_is_selected_by_amf_ue_id_then_only_that_ue_is_released)
{
  cu_cp_ue_index_t ue1 = create_ue_with_amf_ue_id();
  cu_cp_ue_index_t ue2 = create_ue_with_amf_ue_id();
  const test_ue&   t2  = test_ues.at(ue2);
  ASSERT_TRUE(t2.amf_ue_id.has_value());

  ngap->handle_message(generate_part_of_ng_interface_reset({make_item(std::nullopt, t2.amf_ue_id)}));

  ASSERT_EQ(ngap->get_nof_ues(), 1U);
  ASSERT_TRUE(was_ue_release_requested(ue2));
  ASSERT_FALSE(was_ue_release_requested(ue1));
  ASSERT_NE(last_reset_ack(), nullptr);
}

TEST_F(ngap_amf_initiated_reset_test, when_ids_of_an_item_do_not_belong_to_the_same_ue_then_the_ue_is_kept)
{
  cu_cp_ue_index_t ue1 = create_ue_with_amf_ue_id();
  const test_ue&   t1  = test_ues.at(ue1);
  ASSERT_TRUE(t1.amf_ue_id.has_value());

  const amf_ue_id_t other_amf_ue_id = uint_to_amf_ue_id(to_underlying(*t1.amf_ue_id) + 1000);
  ngap->handle_message(generate_part_of_ng_interface_reset({make_item(t1.ran_ue_id, other_amf_ue_id)}));

  ASSERT_EQ(ngap->get_nof_ues(), 1U);
  ASSERT_NE(last_reset_ack(), nullptr);
}

TEST_F(ngap_amf_initiated_reset_test, when_connection_is_unknown_then_no_ue_is_released_and_reset_is_acknowledged)
{
  create_ue_with_amf_ue_id();

  ngap->handle_message(
      generate_part_of_ng_interface_reset({make_item(uint_to_ran_ue_id(0x7777), uint_to_amf_ue_id(0x5555))}));

  ASSERT_EQ(ngap->get_nof_ues(), 1U);
  const auto* ack = last_reset_ack();
  ASSERT_NE(ack, nullptr);
  ASSERT_EQ((*ack)->ue_associated_lc_ng_conn_list.size(), 1U);
}

TEST_F(ngap_amf_initiated_reset_test, when_ue_is_reset_twice_then_it_is_released_once)
{
  cu_cp_ue_index_t ue1 = create_ue_with_amf_ue_id();
  const test_ue&   t1  = test_ues.at(ue1);

  ngap->handle_message(generate_part_of_ng_interface_reset({make_item(t1.ran_ue_id, std::nullopt)}));
  ASSERT_EQ(ngap->get_nof_ues(), 0U);
  ngap->handle_message(generate_part_of_ng_interface_reset({make_item(t1.ran_ue_id, std::nullopt)}));

  ASSERT_EQ(ngap->get_nof_ues(), 0U);
  ASSERT_NE(last_reset_ack(), nullptr);
}
