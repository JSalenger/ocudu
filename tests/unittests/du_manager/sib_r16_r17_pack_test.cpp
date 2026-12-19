// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Pack and unpack tests of the SIBs of releases 16 and 17 that the DU broadcasts when configured.

#include "lib/du/du_high/du_manager/converters/asn1_sys_info_packer.h"
#include "tests/ocudu_test_requirements.h"
#include "ocudu/asn1/rrc_nr/bcch_dl_sch_msg.h"
#include "ocudu/asn1/rrc_nr/sys_info.h"
#include "ocudu/du/du_cell_config_helpers.h"
#include "ocudu/pcap/mac_pcap.h"
#include "ocudu/ran/sib/system_info_config.h"
#include <gtest/gtest.h>

using namespace ocudu;
using namespace odu;

// Global variables for PCAP support, required by du_manager_converters.
bool             g_enable_pcap = false;
ocudu::mac_pcap* g_pcap        = nullptr;

namespace {

/// Builds a cell that broadcasts a single SIB in its own SI message, with the SIB2 that the SIB1 scheduling needs.
du_cell_config make_cell_with_sib(const sib_info& sib, std::optional<unsigned> si_window_position = std::nullopt)
{
  du_cell_config cfg = config_helpers::make_default_du_cell_config();
  cfg.si.si_config.emplace();
  cfg.si.si_config->si_window_len_slots = 10;

  sib2_info sib2;
  sib2.q_hyst                    = q_hyst_t::db4;
  sib2.thresh_serving_low_p      = reselection_threshold_t{14};
  sib2.cell_reselection_priority = cell_reselection_priority_t{4};
  sib2.q_rx_lev_min              = q_rx_lev_min_t{-70};
  sib2.s_intra_search_p          = reselection_threshold_t{31};
  sib2.t_reselection_nr          = t_reselection_t{1};
  cfg.si.si_config->si_sched_info.push_back(si_message_sched_info{{sib_type::sib2}, 32});
  cfg.si.si_config->sibs.push_back(sib_type_info{sib2, value_tag_t{0}});

  cfg.si.si_config->si_sched_info.push_back(si_message_sched_info{{get_sib_info_type(sib)}, 64, si_window_position});
  cfg.si.si_config->sibs.push_back(sib_type_info{sib, value_tag_t{3}});
  return cfg;
}

/// Packs the cell BCCH-DL-SCH messages and returns the decoded SI message that carries the SIB.
asn1::rrc_nr::bcch_dl_sch_msg_s unpack_sib_si_message(const du_cell_config& cfg)
{
  auto msgs = asn1_packer::pack_all_bcch_dl_sch_msgs(cfg);
  // SIB1, the SI message with the SIB2 and the SI message with the SIB under test.
  EXPECT_EQ(msgs.size(), 3U);
  asn1::rrc_nr::bcch_dl_sch_msg_s msg;
  asn1::cbit_ref                  bref{msgs.back().front()};
  EXPECT_EQ(asn1::unpack(msg, bref), asn1::OCUDUASN_SUCCESS);
  return msg;
}

const asn1::rrc_nr::sys_info_ies_s::sib_type_and_info_l_item_c_&
get_first_sib(const asn1::rrc_nr::bcch_dl_sch_msg_s& msg)
{
  return msg.msg.c1().sys_info().crit_exts.sys_info().sib_type_and_info[0];
}

asn1::rrc_nr::sib1_s unpack_sib1(const du_cell_config& cfg)
{
  auto                            msgs = asn1_packer::pack_all_bcch_dl_sch_msgs(cfg);
  asn1::cbit_ref                  bref{msgs.front().front()};
  asn1::rrc_nr::bcch_dl_sch_msg_s msg;
  EXPECT_EQ(asn1::unpack(msg, bref), asn1::OCUDUASN_SUCCESS);
  return msg.msg.c1().sib_type1();
}

plmn_identity plmn(const char* str)
{
  return plmn_identity::parse(str).value();
}

} // namespace

TEST(sib10_pack_test, hrnn_list_round_trips_and_is_listed_in_sib1)
{
  sib10_info sib10;
  sib10.hrnn_list = {"Lab network", "x"};

  du_cell_config cfg = make_cell_with_sib(sib10);

  auto        msg = unpack_sib_si_message(cfg);
  const auto& sib = get_first_sib(msg);
  ASSERT_EQ(sib.type().value, asn1::rrc_nr::sys_info_ies_s::sib_type_and_info_l_item_c_::types_opts::sib10_v1610);
  const auto& out = sib.sib10_v1610();
  ASSERT_EQ(out.hrnn_list_r16.size(), 2U);
  ASSERT_EQ(out.hrnn_list_r16[0].hrnn_r16.size(), 11U);
  EXPECT_EQ(std::string(out.hrnn_list_r16[0].hrnn_r16.data(), out.hrnn_list_r16[0].hrnn_r16.data() + 11),
            "Lab network");
  ASSERT_EQ(out.hrnn_list_r16[1].hrnn_r16.size(), 1U);
  EXPECT_EQ(out.hrnn_list_r16[1].hrnn_r16[0], 'x');

  // SIB10 is signalled in the schedulingInfoList of SIB1, with the SIB type of release 16.
  auto sib1 = unpack_sib1(cfg);
  ASSERT_TRUE(sib1.si_sched_info_present);
  ASSERT_EQ(sib1.si_sched_info.sched_info_list.size(), 2U);
  const auto& map = sib1.si_sched_info.sched_info_list[1].sib_map_info;
  ASSERT_EQ(map.size(), 1U);
  EXPECT_EQ(map[0].type.value, asn1::rrc_nr::sib_type_info_s::type_opts::sib_type10_v1610);
  EXPECT_TRUE(map[0].value_tag_present);
  EXPECT_EQ(map[0].value_tag, 3);
}

TEST(sib10_pack_test, longest_hrnn_is_packed)
{
  sib10_info sib10;
  sib10.hrnn_list.push_back(std::string(sib10_info::max_hrnn_len, 'a'));
  for (unsigned i = 1; i != sib10_info::max_nof_hrnn; ++i) {
    sib10.hrnn_list.push_back("n");
  }
  auto        msg = unpack_sib_si_message(make_cell_with_sib(sib10));
  const auto& out = get_first_sib(msg).sib10_v1610();
  ASSERT_EQ(out.hrnn_list_r16.size(), sib10_info::max_nof_hrnn);
  EXPECT_EQ(out.hrnn_list_r16[0].hrnn_r16.size(), sib10_info::max_hrnn_len);
}

TEST(sib15_pack_test, disaster_info_round_trips_and_is_listed_in_sib1_list2)
{
  sib15_info sib15;
  sib15.common_plmns_with_disaster_condition = {plmn("00101"), plmn("310260")};
  sib15_disaster_info none;
  sib15_disaster_info indication;
  indication.kind = sib15_disaster_info::kind_t::disaster_related_indication;
  sib15_disaster_info common;
  common.kind = sib15_disaster_info::kind_t::common_plmns;
  sib15_disaster_info dedicated;
  dedicated.kind                      = sib15_disaster_info::kind_t::dedicated_plmns;
  dedicated.dedicated_plmns           = {plmn("00102")};
  sib15.applicable_disaster_info_list = {none, indication, common, dedicated};

  du_cell_config cfg = make_cell_with_sib(sib15, 3);

  auto msg = unpack_sib_si_message(cfg);
  ASSERT_EQ(get_first_sib(msg).type().value,
            asn1::rrc_nr::sys_info_ies_s::sib_type_and_info_l_item_c_::types_opts::sib15_v1700);
  const auto& out = get_first_sib(msg).sib15_v1700();
  ASSERT_EQ(out.common_plmns_with_disaster_condition_r17.size(), 2U);
  EXPECT_EQ(out.common_plmns_with_disaster_condition_r17[0].mcc[0], 0);
  EXPECT_EQ(out.common_plmns_with_disaster_condition_r17[0].mnc.size(), 2U);
  EXPECT_EQ(out.common_plmns_with_disaster_condition_r17[1].mnc.size(), 3U);
  ASSERT_EQ(out.applicable_disaster_info_list_r17.size(), 4U);
  EXPECT_EQ(out.applicable_disaster_info_list_r17[0].type().value,
            asn1::rrc_nr::applicable_disaster_info_r17_c::types_opts::no_disaster_roaming_r17);
  EXPECT_EQ(out.applicable_disaster_info_list_r17[1].type().value,
            asn1::rrc_nr::applicable_disaster_info_r17_c::types_opts::disaster_related_ind_r17);
  EXPECT_EQ(out.applicable_disaster_info_list_r17[2].type().value,
            asn1::rrc_nr::applicable_disaster_info_r17_c::types_opts::common_plmns_r17);
  ASSERT_EQ(out.applicable_disaster_info_list_r17[3].type().value,
            asn1::rrc_nr::applicable_disaster_info_r17_c::types_opts::ded_plmns_r17);
  EXPECT_EQ(out.applicable_disaster_info_list_r17[3].ded_plmns_r17().size(), 1U);

  // SIB15 is signalled in the schedulingInfoList2 of SIB1.
  auto sib1 = unpack_sib1(cfg);
  ASSERT_TRUE(sib1.non_crit_ext_present);
  const auto& sib1_v1700 = sib1.non_crit_ext.non_crit_ext.non_crit_ext;
  ASSERT_TRUE(sib1_v1700.si_sched_info_v1700_present);
  const auto& list2 = sib1_v1700.si_sched_info_v1700.sched_info_list2_r17;
  ASSERT_EQ(list2.size(), 1U);
  EXPECT_EQ(list2[0].si_win_position_r17, 3);
  ASSERT_EQ(list2[0].sib_map_info_r17.size(), 1U);
  EXPECT_EQ(list2[0].sib_map_info_r17[0].sib_type_r17.type1_r17().value,
            asn1::rrc_nr::sib_type_info_v1700_s::sib_type_r17_c_::type1_r17_opts::sib_type15);
}

TEST(sib15_pack_test, empty_lists_are_omitted)
{
  auto        msg = unpack_sib_si_message(make_cell_with_sib(sib15_info{}, 3));
  const auto& out = get_first_sib(msg).sib15_v1700();
  EXPECT_TRUE(out.common_plmns_with_disaster_condition_r17.size() == 0);
  EXPECT_TRUE(out.applicable_disaster_info_list_r17.size() == 0);
}

TEST(sib18_pack_test, gin_lists_round_trip_and_are_listed_in_sib1_list2)
{
  sib18_info           sib18;
  sib18_info::gin_elem elem{plmn("00101"), {0x123456789abULL, 0x1ULL}};
  sib18.gin_elem_list.push_back(elem);
  sib18.gins_per_snpn_list.push_back(sib18_info::gins_per_snpn{{true, false, true, true}});
  sib18.gins_per_snpn_list.push_back(sib18_info::gins_per_snpn{});

  du_cell_config cfg = make_cell_with_sib(sib18, 3);

  auto msg = unpack_sib_si_message(cfg);
  ASSERT_EQ(get_first_sib(msg).type().value,
            asn1::rrc_nr::sys_info_ies_s::sib_type_and_info_l_item_c_::types_opts::sib18_v1700);
  const auto& out = get_first_sib(msg).sib18_v1700();
  ASSERT_EQ(out.gin_elem_list_r17.size(), 1U);
  ASSERT_EQ(out.gin_elem_list_r17[0].nid_list_r17.size(), 2U);
  EXPECT_EQ(out.gin_elem_list_r17[0].nid_list_r17[0].to_number(), 0x123456789abULL);
  EXPECT_EQ(out.gin_elem_list_r17[0].nid_list_r17[1].to_number(), 0x1ULL);
  ASSERT_EQ(out.gins_per_sn_pn_list_r17.size(), 2U);
  ASSERT_TRUE(out.gins_per_sn_pn_list_r17[0].supported_gi_ns_r17_present);
  EXPECT_EQ(out.gins_per_sn_pn_list_r17[0].supported_gi_ns_r17.to_string(), "1011");
  EXPECT_FALSE(out.gins_per_sn_pn_list_r17[1].supported_gi_ns_r17_present);

  auto sib1 = unpack_sib1(cfg);
  ASSERT_TRUE(sib1.non_crit_ext_present);
  const auto& list2 = sib1.non_crit_ext.non_crit_ext.non_crit_ext.si_sched_info_v1700.sched_info_list2_r17;
  ASSERT_EQ(list2.size(), 1U);
  EXPECT_EQ(list2[0].sib_map_info_r17[0].sib_type_r17.type1_r17().value,
            asn1::rrc_nr::sib_type_info_v1700_s::sib_type_r17_c_::type1_r17_opts::sib_type18);
}

TEST(sib13_pack_test, containers_round_trip_and_sib_is_listed_in_sib1)
{
  sib13_info sib13;
  sib13.sl_v2x_cfg_common = {0x01, 0x02, 0x03, 0x04, 0x05};
  sib13.sib26             = {0xaa, 0xbb};
  sib13.tdd_cfg           = {0xcc};

  du_cell_config cfg = make_cell_with_sib(sib13);
  auto           msg = unpack_sib_si_message(cfg);
  const auto&    sib = get_first_sib(msg);
  ASSERT_EQ(sib.type().value, asn1::rrc_nr::sys_info_ies_s::sib_type_and_info_l_item_c_::types_opts::sib13_v1610);
  const auto& out = sib.sib13_v1610();
  EXPECT_EQ(std::vector<uint8_t>(out.sl_v2x_cfg_common_r16.begin(), out.sl_v2x_cfg_common_r16.end()),
            sib13.sl_v2x_cfg_common);
  EXPECT_EQ(std::vector<uint8_t>(out.dummy.begin(), out.dummy.end()), sib13.sib26);
  EXPECT_EQ(std::vector<uint8_t>(out.tdd_cfg_r16.begin(), out.tdd_cfg_r16.end()), sib13.tdd_cfg);

  // SIB13 is signalled in the schedulingInfoList of SIB1, with the SIB type of release 16.
  auto sib1 = unpack_sib1(cfg);
  ASSERT_EQ(sib1.si_sched_info.sched_info_list.size(), 2U);
  const auto& map = sib1.si_sched_info.sched_info_list[1].sib_map_info;
  ASSERT_EQ(map.size(), 1U);
  EXPECT_EQ(map[0].type.value, asn1::rrc_nr::sib_type_info_s::type_opts::sib_type13_v1610);
  EXPECT_TRUE(map[0].value_tag_present);
  EXPECT_EQ(map[0].value_tag, 3);
}

TEST(sib14_pack_test, container_round_trips_and_sib_is_listed_in_sib1)
{
  sib14_info sib14;
  sib14.sl_v2x_cfg_common_ext = {0x10, 0x20, 0x30};

  du_cell_config cfg = make_cell_with_sib(sib14);
  auto           msg = unpack_sib_si_message(cfg);
  const auto&    sib = get_first_sib(msg);
  ASSERT_EQ(sib.type().value, asn1::rrc_nr::sys_info_ies_s::sib_type_and_info_l_item_c_::types_opts::sib14_v1610);
  const auto& out = sib.sib14_v1610();
  EXPECT_EQ(std::vector<uint8_t>(out.sl_v2x_cfg_common_ext_r16.begin(), out.sl_v2x_cfg_common_ext_r16.end()),
            sib14.sl_v2x_cfg_common_ext);

  auto sib1 = unpack_sib1(cfg);
  ASSERT_EQ(sib1.si_sched_info.sched_info_list.size(), 2U);
  EXPECT_EQ(sib1.si_sched_info.sched_info_list[1].sib_map_info[0].type.value,
            asn1::rrc_nr::sib_type_info_s::type_opts::sib_type14_v1610);
}

TEST(sib12_pack_test, container_is_split_in_segments)
{
  sib12_info sib12;
  for (unsigned i = 0; i != 250; ++i) {
    sib12.container.push_back(static_cast<uint8_t>(i));
  }
  du_cell_config cfg  = make_cell_with_sib(sib12);
  auto           msgs = asn1_packer::pack_all_bcch_dl_sch_msgs(cfg);
  ASSERT_EQ(msgs.size(), 3U);
  // 250 bytes in segments of 100 bytes.
  ASSERT_EQ(msgs.back().size(), 3U);
  std::vector<uint8_t> joined;
  for (unsigned i = 0; i != 3; ++i) {
    asn1::rrc_nr::bcch_dl_sch_msg_s msg;
    asn1::cbit_ref                  bref{msgs.back()[i]};
    ASSERT_EQ(asn1::unpack(msg, bref), asn1::OCUDUASN_SUCCESS);
    const auto& out = get_first_sib(msg).sib12_v1610();
    EXPECT_EQ(out.segment_num_r16, i);
    EXPECT_EQ(out.segment_type_r16.value,
              i == 2 ? asn1::rrc_nr::sib12_r16_s::segment_type_r16_opts::last_segment
                     : asn1::rrc_nr::sib12_r16_s::segment_type_r16_opts::not_last_segment);
    for (uint8_t b : out.segment_container_r16) {
      joined.push_back(b);
    }
  }
  EXPECT_EQ(joined, sib12.container);

  auto        sib1 = unpack_sib1(cfg);
  const auto& map  = sib1.si_sched_info.sched_info_list[1].sib_map_info;
  ASSERT_EQ(map.size(), 1U);
  EXPECT_EQ(map[0].type.value, asn1::rrc_nr::sib_type_info_s::type_opts::sib_type12_v1610);
}

TEST(sib17_pack_test, small_container_uses_one_segment_and_is_listed_in_sib1_list2)
{
  sib17_info sib17;
  sib17.container    = {0xde, 0xad, 0xbe, 0xef};
  du_cell_config cfg = make_cell_with_sib(sib17, 3);

  auto msgs = asn1_packer::pack_all_bcch_dl_sch_msgs(cfg);
  ASSERT_EQ(msgs.back().size(), 1U);
  asn1::rrc_nr::bcch_dl_sch_msg_s msg;
  asn1::cbit_ref                  bref{msgs.back().front()};
  ASSERT_EQ(asn1::unpack(msg, bref), asn1::OCUDUASN_SUCCESS);
  const auto& out = get_first_sib(msg).sib17_v1700();
  EXPECT_EQ(out.segment_num_r17, 0);
  EXPECT_EQ(out.segment_type_r17.value, asn1::rrc_nr::sib17_r17_s::segment_type_r17_opts::last_segment);
  ASSERT_EQ(out.segment_container_r17.length(), 4U);

  auto sib1 = unpack_sib1(cfg);
  ASSERT_TRUE(sib1.non_crit_ext_present);
  const auto& list2 = sib1.non_crit_ext.non_crit_ext.non_crit_ext.si_sched_info_v1700.sched_info_list2_r17;
  ASSERT_EQ(list2.size(), 1U);
  EXPECT_EQ(list2[0].sib_map_info_r17[0].sib_type_r17.type1_r17().value,
            asn1::rrc_nr::sib_type_info_v1700_s::sib_type_r17_c_::type1_r17_opts::sib_type17);
}

TEST(sib11_pack_test, nr_carriers_round_trip_and_are_listed_in_sib1)
{
  sib11_info::nr_carrier first;
  first.carrier_freq      = 632628;
  first.ssb_scs           = subcarrier_spacing::kHz30;
  first.meas_cells        = {pci_range_t{10, pci_range_t::range_t::n4}};
  first.report_quantities = sib11_info::report_quantities_t::rsrp;
  first.idle_rsrp_thres   = 40;
  sib11_info::nr_carrier second;
  second.carrier_freq = 520000;

  sib11_info sib11;
  sib11.nr_carriers = {first, second};

  du_cell_config cfg = make_cell_with_sib(sib11);

  auto msg = unpack_sib_si_message(cfg);
  ASSERT_EQ(get_first_sib(msg).type().value,
            asn1::rrc_nr::sys_info_ies_s::sib_type_and_info_l_item_c_::types_opts::sib11_v1610);
  const auto& out = get_first_sib(msg).sib11_v1610();
  ASSERT_TRUE(out.meas_idle_cfg_sib_r16_present);
  const auto& carriers = out.meas_idle_cfg_sib_r16.meas_idle_carrier_list_nr_r16;
  ASSERT_EQ(carriers.size(), 2U);
  EXPECT_EQ(carriers[0].carrier_freq_r16, 632628U);
  EXPECT_EQ(carriers[0].ssb_subcarrier_spacing_r16.value, asn1::rrc_nr::subcarrier_spacing_opts::khz30);
  ASSERT_EQ(carriers[0].meas_cell_list_nr_r16.size(), 1U);
  EXPECT_EQ(carriers[0].meas_cell_list_nr_r16[0].start, 10);
  EXPECT_EQ(carriers[0].report_quantities_r16.value,
            asn1::rrc_nr::meas_idle_carrier_nr_r16_s::report_quantities_r16_opts::rsrp);
  ASSERT_TRUE(carriers[0].quality_thres_r16_present);
  ASSERT_TRUE(carriers[0].quality_thres_r16.idle_rsrp_thres_nr_r16_present);
  EXPECT_EQ(carriers[0].quality_thres_r16.idle_rsrp_thres_nr_r16, 40);
  EXPECT_FALSE(carriers[0].quality_thres_r16.idle_rsrq_thres_nr_r16_present);
  EXPECT_FALSE(carriers[1].quality_thres_r16_present);
  EXPECT_EQ(carriers[1].carrier_freq_r16, 520000U);

  auto        sib1 = unpack_sib1(cfg);
  const auto& map  = sib1.si_sched_info.sched_info_list[1].sib_map_info;
  ASSERT_EQ(map.size(), 1U);
  EXPECT_EQ(map[0].type.value, asn1::rrc_nr::sib_type_info_s::type_opts::sib_type11_v1610);
}
