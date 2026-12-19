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

/// Tests the NAS Non Delivery Indication procedure, as per TS 38.413, 8.6.4.
class ngap_nas_non_delivery_test : public ngap_test
{
protected:
  ngap_nas_non_delivery_test() { report_fatal_error_if_not(run_ng_setup(), "NG Setup failed"); }

  bool last_message_is_nas_non_delivery_indication() const
  {
    const ngap_message& msg = n2_gw.last_ngap_msgs.back();
    return msg.pdu.type().value == asn1::ngap::ngap_pdu_c::types_opts::init_msg and
           msg.pdu.init_msg().value.type().value ==
               asn1::ngap::ngap_elem_procs_o::init_msg_c::types_opts::nas_non_delivery_ind;
  }
};

TEST_F(ngap_nas_non_delivery_test, when_nas_pdu_cannot_be_delivered_then_nas_non_delivery_indication_is_sent)
{
  cu_cp_ue_index_t ue_index         = create_ue();
  test_ue&         ue               = test_ues.at(ue_index);
  ue.rrc_ue_handler.deliver_nas_pdu = false;

  const byte_buffer nas_pdu = byte_buffer::create({0x7e, 0x00, 0x56, 0x01}).value();
  ue.amf_ue_id              = uint_to_amf_ue_id(42);
  ngap->handle_message(generate_downlink_nas_transport_message(*ue.amf_ue_id, *ue.ran_ue_id, nas_pdu.copy()));

  ASSERT_TRUE(last_message_is_nas_non_delivery_indication());
  const auto& ind = n2_gw.last_ngap_msgs.back().pdu.init_msg().value.nas_non_delivery_ind();
  EXPECT_EQ(ind->amf_ue_ngap_id, 42U);
  EXPECT_EQ(ind->ran_ue_ngap_id, to_underlying(*ue.ran_ue_id));
  EXPECT_EQ(ind->nas_pdu, nas_pdu);
  EXPECT_EQ(asn1_to_cause(ind->cause), ngap_cause_t{ngap_cause_radio_network_t::radio_conn_with_ue_lost});
}

TEST_F(ngap_nas_non_delivery_test, when_nas_pdu_is_delivered_then_no_indication_is_sent)
{
  cu_cp_ue_index_t ue_index = create_ue();
  const size_t     nof_msgs = n2_gw.last_ngap_msgs.size();

  run_dl_nas_transport(ue_index);

  EXPECT_EQ(n2_gw.last_ngap_msgs.size(), nof_msgs);
  EXPECT_FALSE(last_message_is_nas_non_delivery_indication());
}
