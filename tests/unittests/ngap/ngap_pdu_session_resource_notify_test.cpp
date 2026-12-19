// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "ngap_test_helpers.h"
#include "ocudu/asn1/ngap/ngap_pdu_contents.h"
#include "ocudu/ngap/ngap_pdu_session_notify.h"
#include <gtest/gtest.h>

using namespace ocudu;
using namespace ocucp;

class ngap_pdu_session_resource_notify_test : public ngap_test
{
protected:
  /// Creates a UE that has an AMF UE ID and clears the messages sent so far.
  cu_cp_ue_index_t create_ue_with_amf_id()
  {
    cu_cp_ue_index_t ue_index = create_ue();
    run_dl_nas_transport(ue_index);
    n2_gw.last_ngap_msgs.clear();
    return ue_index;
  }

  const asn1::ngap::pdu_session_res_notify_s* last_notify() const
  {
    if (n2_gw.last_ngap_msgs.empty()) {
      return nullptr;
    }
    const ngap_message& msg = n2_gw.last_ngap_msgs.back();
    if (msg.pdu.type().value != asn1::ngap::ngap_pdu_c::types_opts::init_msg or
        msg.pdu.init_msg().value.type() !=
            asn1::ngap::ngap_elem_procs_o::init_msg_c::types_opts::pdu_session_res_notify) {
      return nullptr;
    }
    return &msg.pdu.init_msg().value.pdu_session_res_notify();
  }
};

TEST_F(ngap_pdu_session_resource_notify_test, released_qos_flows_are_reported_in_notify_transfer)
{
  cu_cp_ue_index_t ue_index = create_ue_with_amf_id();

  ngap_pdu_session_resource_notify msg;
  msg.ue_index = ue_index;
  msg.notify_items.push_back(
      {uint_to_pdu_session_id(1),
       {{uint_to_qos_flow_id(1), ngap_cause_t{ngap_cause_radio_network_t::radio_conn_with_ue_lost}},
        {uint_to_qos_flow_id(2), ngap_cause_t{ngap_cause_radio_network_t::unspecified}}}});

  ASSERT_TRUE(ngap->handle_pdu_session_resource_notify(msg));

  const auto* notify = last_notify();
  ASSERT_NE(notify, nullptr);
  ASSERT_TRUE((*notify)->pdu_session_res_notify_list_present);
  ASSERT_FALSE((*notify)->pdu_session_res_released_list_not_present);
  ASSERT_EQ((*notify)->pdu_session_res_notify_list.size(), 1);
  EXPECT_EQ((*notify)->pdu_session_res_notify_list[0].pdu_session_id, 1);

  // The transfer container holds the released QoS flows with their causes.
  asn1::ngap::pdu_session_res_notify_transfer_s transfer;
  asn1::cbit_ref bref((*notify)->pdu_session_res_notify_list[0].pdu_session_res_notify_transfer);
  ASSERT_EQ(asn1::unpack(transfer, bref), asn1::OCUDUASN_SUCCESS);
  ASSERT_EQ(transfer.qos_flow_released_list.size(), 2);
  EXPECT_EQ(transfer.qos_flow_released_list[0].qos_flow_id, 1);
  EXPECT_EQ(transfer.qos_flow_released_list[0].cause.type(), asn1::ngap::cause_c::types_opts::radio_network);
  EXPECT_EQ(transfer.qos_flow_released_list[1].qos_flow_id, 2);
  EXPECT_EQ(transfer.qos_flow_notify_list.size(), 0);
}

TEST_F(ngap_pdu_session_resource_notify_test, released_pdu_session_is_reported_in_released_list)
{
  cu_cp_ue_index_t ue_index = create_ue_with_amf_id();

  ngap_pdu_session_resource_notify msg;
  msg.ue_index = ue_index;
  msg.released_items.push_back(
      {uint_to_pdu_session_id(5), ngap_cause_t{ngap_cause_radio_network_t::radio_conn_with_ue_lost}});

  ASSERT_TRUE(ngap->handle_pdu_session_resource_notify(msg));

  const auto* notify = last_notify();
  ASSERT_NE(notify, nullptr);
  ASSERT_FALSE((*notify)->pdu_session_res_notify_list_present);
  ASSERT_TRUE((*notify)->pdu_session_res_released_list_not_present);
  ASSERT_EQ((*notify)->pdu_session_res_released_list_not.size(), 1);
  EXPECT_EQ((*notify)->pdu_session_res_released_list_not[0].pdu_session_id, 5);

  asn1::ngap::pdu_session_res_notify_released_transfer_s transfer;
  asn1::cbit_ref bref((*notify)->pdu_session_res_released_list_not[0].pdu_session_res_notify_released_transfer);
  ASSERT_EQ(asn1::unpack(transfer, bref), asn1::OCUDUASN_SUCCESS);
  EXPECT_EQ(transfer.cause.type(), asn1::ngap::cause_c::types_opts::radio_network);
}

TEST_F(ngap_pdu_session_resource_notify_test, notify_carries_the_amf_ue_id_of_the_ngap_context)
{
  cu_cp_ue_index_t ue_index = create_ue_with_amf_id();

  ngap_pdu_session_resource_notify msg;
  msg.ue_index = ue_index;
  msg.released_items.push_back({uint_to_pdu_session_id(1), ngap_cause_t{ngap_cause_radio_network_t::unspecified}});
  ASSERT_TRUE(ngap->handle_pdu_session_resource_notify(msg));

  const auto* notify = last_notify();
  ASSERT_NE(notify, nullptr);
  EXPECT_EQ((*notify)->amf_ue_ngap_id, to_underlying(ngap->get_amf_ue_id(ue_index)));
}

TEST_F(ngap_pdu_session_resource_notify_test, notify_for_unknown_ue_is_dropped)
{
  create_ue_with_amf_id();

  ngap_pdu_session_resource_notify msg;
  msg.ue_index = cu_cp_ue_index_t::max;
  msg.released_items.push_back({uint_to_pdu_session_id(1), ngap_cause_t{ngap_cause_radio_network_t::unspecified}});

  EXPECT_FALSE(ngap->handle_pdu_session_resource_notify(msg));
  EXPECT_EQ(last_notify(), nullptr);
}

TEST_F(ngap_pdu_session_resource_notify_test, notify_without_content_is_dropped)
{
  cu_cp_ue_index_t ue_index = create_ue_with_amf_id();

  ngap_pdu_session_resource_notify msg;
  msg.ue_index = ue_index;
  // A PDU session without released QoS flows has nothing to report.
  msg.notify_items.push_back({uint_to_pdu_session_id(1), {}});

  EXPECT_FALSE(ngap->handle_pdu_session_resource_notify(msg));
  EXPECT_EQ(last_notify(), nullptr);
}

TEST_F(ngap_pdu_session_resource_notify_test, notified_qos_flows_are_reported_in_the_qos_flow_notify_list)
{
  cu_cp_ue_index_t ue_index = create_ue_with_amf_id();

  ngap_pdu_session_resource_notify msg;
  msg.ue_index = ue_index;
  ngap_pdu_session_res_notify_item item;
  item.pdu_session_id = uint_to_pdu_session_id(1);
  item.notified_qos_flows.push_back({uint_to_qos_flow_id(1), false});
  item.notified_qos_flows.push_back({uint_to_qos_flow_id(2), true});
  msg.notify_items.push_back(item);

  ASSERT_TRUE(ngap->handle_pdu_session_resource_notify(msg));

  const auto* notify = last_notify();
  ASSERT_NE(notify, nullptr);
  ASSERT_EQ((*notify)->pdu_session_res_notify_list.size(), 1);
  asn1::ngap::pdu_session_res_notify_transfer_s transfer;
  asn1::cbit_ref bref((*notify)->pdu_session_res_notify_list[0].pdu_session_res_notify_transfer);
  ASSERT_EQ(asn1::unpack(transfer, bref), asn1::OCUDUASN_SUCCESS);
  ASSERT_EQ(transfer.qos_flow_notify_list.size(), 2);
  EXPECT_EQ(transfer.qos_flow_notify_list[0].qos_flow_id, 1);
  EXPECT_EQ(transfer.qos_flow_notify_list[0].notif_cause.value, asn1::ngap::notif_cause_opts::not_fulfilled);
  EXPECT_EQ(transfer.qos_flow_notify_list[1].qos_flow_id, 2);
  EXPECT_EQ(transfer.qos_flow_notify_list[1].notif_cause.value, asn1::ngap::notif_cause_opts::fulfilled);
  EXPECT_EQ(transfer.qos_flow_released_list.size(), 0);
}
