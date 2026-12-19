// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "lib/du/du_high/du_manager/converters/asn1_sys_info_packer.h"
#include "ocudu/asn1/rrc_nr/sys_info.h"
#include "ocudu/du/du_cell_config_helpers.h"
#include "ocudu/pcap/mac_pcap.h"
#include <gtest/gtest.h>

using namespace ocudu;
using namespace odu;

// Global variables for PCAP support, required by du_manager_converters.
bool             g_enable_pcap = false;
ocudu::mac_pcap* g_pcap        = nullptr;

static void pack_and_unpack_sib1(const du_cell_config& cell_cfg, asn1::rrc_nr::sib1_s& sib1)
{
  byte_buffer    buf = asn1_packer::pack_sib1(cell_cfg);
  asn1::cbit_ref bref{buf};
  ASSERT_EQ(asn1::unpack(sib1, bref), asn1::OCUDUASN_SUCCESS);
}

TEST(asn1_sib1_uac_barring_test, default_cell_omits_uac_barring_info)
{
  du_cell_config cell_cfg = config_helpers::make_default_du_cell_config();

  asn1::rrc_nr::sib1_s sib1;
  pack_and_unpack_sib1(cell_cfg, sib1);

  EXPECT_FALSE(sib1.uac_barr_info_present);
}

TEST(asn1_sib1_uac_barring_test, configured_barring_set_survives_pack_and_unpack)
{
  du_cell_config cell_cfg                  = config_helpers::make_default_du_cell_config();
  cell_cfg.si.uac_barring.access_categories      = {3, 7};
  cell_cfg.si.uac_barring.barring_factor_percent = 50;
  cell_cfg.si.uac_barring.barring_time           = std::chrono::seconds(16);
  cell_cfg.si.uac_barring.access_identities      = {1, 3};

  asn1::rrc_nr::sib1_s sib1;
  pack_and_unpack_sib1(cell_cfg, sib1);

  ASSERT_TRUE(sib1.uac_barr_info_present);
  const auto& uac = sib1.uac_barr_info;

  ASSERT_EQ(uac.uac_barr_info_set_list.size(), 1);
  EXPECT_EQ(uac.uac_barr_info_set_list[0].uac_barr_factor.value,
            asn1::rrc_nr::uac_barr_info_set_s::uac_barr_factor_opts::p50);
  EXPECT_EQ(uac.uac_barr_info_set_list[0].uac_barr_time.value, asn1::rrc_nr::uac_barr_info_set_s::uac_barr_time_opts::s16);
  // Leftmost bit is access identity 1.
  EXPECT_EQ(uac.uac_barr_info_set_list[0].uac_barr_for_access_id.to_string(), "1010000");

  ASSERT_EQ(uac.uac_barr_for_common.size(), 2);
  EXPECT_EQ(uac.uac_barr_for_common[0].access_category, 3);
  EXPECT_EQ(uac.uac_barr_for_common[1].access_category, 7);
  EXPECT_EQ(uac.uac_barr_for_common[0].uac_barr_info_set_idx, 1);
}
