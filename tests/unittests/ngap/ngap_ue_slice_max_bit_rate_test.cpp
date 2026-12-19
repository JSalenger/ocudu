// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "lib/ngap/ngap_asn1_helpers.h"
#include "ocudu/ngap/ngap_message.h"
#include "tests/unittests/ngap/ngap_test_messages.h"
#include <gtest/gtest.h>

using namespace ocudu;
using namespace ocucp;

TEST(ngap_ue_slice_max_bit_rate_test, initial_context_setup_request_carries_the_slice_max_bit_rate_list)
{
  ngap_message msg = generate_valid_initial_context_setup_request_message(uint_to_amf_ue_id(1), uint_to_ran_ue_id(2));
  auto&        asn1_req = msg.pdu.init_msg().value.init_context_setup_request();

  asn1_req->ue_slice_max_bit_rate_list_present = true;
  asn1::ngap::ue_slice_max_bit_rate_item_s with_sd;
  with_sd.s_nssai.sst.from_number(1);
  with_sd.s_nssai.sd_present = true;
  with_sd.s_nssai.sd.from_number(0xabcdef);
  with_sd.ue_slice_max_bit_rate_dl = 5000;
  with_sd.ue_slice_max_bit_rate_ul = 600;
  asn1_req->ue_slice_max_bit_rate_list.push_back(with_sd);
  asn1::ngap::ue_slice_max_bit_rate_item_s no_sd;
  no_sd.s_nssai.sst.from_number(2);
  no_sd.ue_slice_max_bit_rate_dl = 7;
  no_sd.ue_slice_max_bit_rate_ul = 8;
  asn1_req->ue_slice_max_bit_rate_list.push_back(no_sd);

  ngap_init_context_setup_request request;
  ASSERT_TRUE(fill_ngap_initial_context_setup_request(request, asn1_req));

  ASSERT_EQ(request.ue_slice_max_bit_rate_list.size(), 2U);
  ASSERT_EQ(request.ue_slice_max_bit_rate_list[0].s_nssai.sst.value(), 1U);
  ASSERT_EQ(request.ue_slice_max_bit_rate_list[0].s_nssai.sd.value(), 0xabcdefU);
  ASSERT_EQ(request.ue_slice_max_bit_rate_list[0].dl, 5000U);
  ASSERT_EQ(request.ue_slice_max_bit_rate_list[0].ul, 600U);
  ASSERT_EQ(request.ue_slice_max_bit_rate_list[1].s_nssai.sst.value(), 2U);
  ASSERT_FALSE(request.ue_slice_max_bit_rate_list[1].s_nssai.sd.is_set());
  ASSERT_EQ(request.ue_slice_max_bit_rate_list[1].ul, 8U);
}

TEST(ngap_ue_slice_max_bit_rate_test, request_without_the_ie_has_an_empty_list)
{
  ngap_message msg = generate_valid_initial_context_setup_request_message(uint_to_amf_ue_id(1), uint_to_ran_ue_id(2));
  ngap_init_context_setup_request request;
  ASSERT_TRUE(fill_ngap_initial_context_setup_request(request, msg.pdu.init_msg().value.init_context_setup_request()));
  ASSERT_TRUE(request.ue_slice_max_bit_rate_list.empty());
}
