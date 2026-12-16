// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "csi_rs.h"
#include "helpers.h"
#include <gtest/gtest.h>

using namespace ocudu;
using namespace fapi_adaptor;
using namespace unittests;

/// Converts the given MAC CSI-RS PDU into a FAPI one.
static fapi::dl_csi_rs_pdu convert_csi_rs(const csi_rs_info& mac_pdu)
{
  fapi::dl_tti_request         msg;
  fapi::dl_tti_request_builder builder(msg);
  convert_csi_rs_mac_to_fapi(builder, mac_pdu);
  EXPECT_EQ(1, msg.csi_rs_pdus.size());
  return msg.csi_rs_pdus.front();
}

TEST(mac_fapi_csi_rs_pdu_conversor_test, csi_rs_with_default_precoding_is_neither_precoded_nor_beamformed)
{
  mac_dl_sched_result_test_helper helper = build_valid_mac_dl_sched_result_with_all_supported_pdus();
  csi_rs_info                     pdu    = helper.result.dl_res.csi_rs().front();
  pdu.precoding_and_beamforming          = make_default_precoding();

  fapi::dl_csi_rs_pdu fapi_pdu = convert_csi_rs(pdu);

  EXPECT_TRUE(std::holds_alternative<std::monostate>(fapi_pdu.precoding_and_beamforming.scheme));
}

TEST(mac_fapi_csi_rs_pdu_conversor_test, beamformed_csi_rs_carries_its_beam)
{
  beam_identifier beam_id = to_beam_id(3);

  mac_dl_sched_result_test_helper helper = build_valid_mac_dl_sched_result_with_all_supported_pdus();
  csi_rs_info                     pdu    = helper.result.dl_res.csi_rs().front();
  pdu.precoding_and_beamforming          = make_single_beam_precoding(beam_id);

  fapi::dl_csi_rs_pdu fapi_pdu = convert_csi_rs(pdu);

  EXPECT_EQ(get_pm_index(fapi_pdu.precoding_and_beamforming), nullptr);
  EXPECT_EQ(precoding_beam_list({beam_id}), get_beams(fapi_pdu.precoding_and_beamforming));
}
