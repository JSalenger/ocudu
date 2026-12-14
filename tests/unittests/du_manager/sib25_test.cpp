// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Unit tests for the packing of SIB25 and of the SIB4 and SIB5 TN area identity lists.

#include "lib/du/du_high/du_manager/converters/asn1_sys_info_packer.h"
#include "ocudu/asn1/rrc_nr/bcch_dl_sch_msg.h"
#include "ocudu/asn1/rrc_nr/sys_info.h"
#include "ocudu/du/du_cell_config_helpers.h"
#include "ocudu/lpp/reference_location.h"
#include "ocudu/pcap/mac_pcap.h"
#include "ocudu/ran/sib/system_info_config.h"
#include <gtest/gtest.h>

using namespace ocudu;
using namespace odu;

// Global variables for PCAP support, required by du_manager_converters.
bool             g_enable_pcap = false;
ocudu::mac_pcap* g_pcap        = nullptr;

static sib25_info make_sib25_info()
{
  sib25_info sib25;
  sib25.coverage_areas.push_back({tn_area_id_t{1}, reference_location{48.85, 2.35}, 5000});
  sib25.coverage_areas.push_back({tn_area_id_t{7}, reference_location{-33.87, 151.21}, 65535});
  return sib25;
}

static inter_freq_carrier_freq_info make_nr_freq(uint32_t arfcn, std::initializer_list<uint8_t> tn_area_ids)
{
  inter_freq_carrier_freq_info freq;
  freq.arfcn                      = arfcn;
  freq.ssb_scs                    = subcarrier_spacing::kHz30;
  freq.derive_ssb_index_from_cell = true;
  freq.q_rx_lev_min               = q_rx_lev_min_t{-70};
  freq.thresh_x_high_p            = reselection_threshold_t{16};
  freq.thresh_x_low_p             = reselection_threshold_t{4};
  for (uint8_t id : tn_area_ids) {
    freq.tn_area_ids.push_back(tn_area_id_t{id});
  }
  return freq;
}

static carrier_freq_eutra make_eutra_freq(uint32_t earfcn, std::initializer_list<uint8_t> tn_area_ids)
{
  carrier_freq_eutra freq;
  freq.earfcn                 = earfcn;
  freq.allowed_meas_bandwidth = eutra_allowed_meas_bandwidth_t::mbw50;
  freq.presence_antenna_port1 = false;
  freq.thresh_x_high          = reselection_threshold_t{16};
  freq.thresh_x_low           = reselection_threshold_t{4};
  freq.q_rx_lev_min           = q_rx_lev_min_t{-70};
  freq.q_qual_min             = -34;
  freq.p_max_eutra            = 23;
  for (uint8_t id : tn_area_ids) {
    freq.tn_area_ids.push_back(tn_area_id_t{id});
  }
  return freq;
}

/// Cell broadcasting SIB4, SIB5 and SIB25, each in an SI message of its own.
static du_cell_config make_cell_config(sib4_info sib4, sib5_info sib5)
{
  du_cell_config cfg = config_helpers::make_default_du_cell_config();
  cfg.si.si_config.emplace();
  si_scheduling_info_config& si_cfg = *cfg.si.si_config;
  si_cfg.si_window_len_slots        = 10;
  si_cfg.si_sched_info.push_back(si_message_sched_info{{sib_type::sib4}, 32});
  si_cfg.si_sched_info.push_back(si_message_sched_info{{sib_type::sib5}, 32});
  si_cfg.si_sched_info.push_back(si_message_sched_info{{sib_type::sib25}, 64, 3});
  si_cfg.sibs.push_back(sib_type_info{std::move(sib4), value_tag_t{0}});
  si_cfg.sibs.push_back(sib_type_info{std::move(sib5), value_tag_t{0}});
  si_cfg.sibs.push_back(sib_type_info{make_sib25_info(), value_tag_t{3}});
  return cfg;
}

static du_cell_config make_cell_config()
{
  sib4_info sib4;
  sib4.inter_freq_carrier_freq_list = {make_nr_freq(649632, {}), make_nr_freq(650000, {1, 7})};
  sib5_info sib5;
  sib5.t_reselection_eutra     = t_reselection_t{1};
  sib5.carrier_freq_list_eutra = {make_eutra_freq(1575, {7}), make_eutra_freq(3350, {})};
  return make_cell_config(std::move(sib4), std::move(sib5));
}

/// Unpacks the only SIB of a packed SI message.
static asn1::rrc_nr::sys_info_ies_s::sib_type_and_info_l_item_c_ unpack_sib(const bcch_dl_sch_payload_type& si_msg)
{
  asn1::rrc_nr::bcch_dl_sch_msg_s msg;
  asn1::cbit_ref                  bref{si_msg.front()};
  report_fatal_error_if_not(asn1::unpack(msg, bref) == asn1::OCUDUASN_SUCCESS, "Failed to unpack SI message");
  const auto& sibs = msg.msg.c1().sys_info().crit_exts.sys_info().sib_type_and_info;
  report_fatal_error_if_not(sibs.size() == 1, "Test SI messages carry a single SIB");
  return sibs[0];
}

TEST(sib25_test, sib1_lists_sib25_in_scheduling_info_list2_with_its_value_tag)
{
  const byte_buffer    buf = asn1_packer::pack_sib1(make_cell_config());
  asn1::cbit_ref       bref{buf};
  asn1::rrc_nr::sib1_s sib1;
  ASSERT_EQ(asn1::unpack(sib1, bref), asn1::OCUDUASN_SUCCESS);

  const auto& v1700 = sib1.non_crit_ext.non_crit_ext.non_crit_ext;
  ASSERT_TRUE(v1700.si_sched_info_v1700_present);
  ASSERT_EQ(v1700.si_sched_info_v1700.sched_info_list2_r17.size(), 1);
  const auto& sched_info = v1700.si_sched_info_v1700.sched_info_list2_r17[0];
  EXPECT_EQ(sched_info.si_win_position_r17, 3);
  ASSERT_EQ(sched_info.sib_map_info_r17.size(), 1);
  const auto& type_info = sched_info.sib_map_info_r17[0];
  EXPECT_EQ(type_info.sib_type_r17.type1_r17().value,
            asn1::rrc_nr::sib_type_info_v1700_s::sib_type_r17_c_::type1_r17_opts::sib_type25_v1800);
  ASSERT_TRUE(type_info.value_tag_r17_present);
  EXPECT_EQ(type_info.value_tag_r17, 3);
}

TEST(sib25_test, sib25_carries_the_configured_coverage_areas)
{
  const sib25_info expected = make_sib25_info();
  const auto       msgs     = asn1_packer::pack_all_bcch_dl_sch_msgs(make_cell_config());
  ASSERT_EQ(msgs.size(), 4);

  const auto sib = unpack_sib(msgs[3]);
  ASSERT_EQ(sib.type().value, asn1::rrc_nr::sys_info_ies_s::sib_type_and_info_l_item_c_::types_opts::sib25_v1800);
  const auto& areas = sib.sib25_v1800().coverage_area_info_list_r18;
  ASSERT_EQ(areas.size(), expected.coverage_areas.size());
  for (unsigned i = 0, e = areas.size(); i != e; ++i) {
    const auto& in = expected.coverage_areas[i];
    EXPECT_EQ(areas[i].tn_area_id_r18, in.tn_area_id.value());
    EXPECT_EQ(areas[i].tn_distance_radius_r18, in.distance_radius_m);
    const std::optional<reference_location> loc = lpp::unpack_reference_location(areas[i].tn_ref_location_r18.copy());
    ASSERT_TRUE(loc.has_value());
    EXPECT_NEAR(loc->latitude, in.ref_location.latitude, 1e-4);
    EXPECT_NEAR(loc->longitude, in.ref_location.longitude, 1e-4);
  }
}

TEST(sib25_test, sib4_and_sib5_tn_area_id_lists_follow_their_frequency_lists)
{
  const auto msgs = asn1_packer::pack_all_bcch_dl_sch_msgs(make_cell_config());
  ASSERT_EQ(msgs.size(), 4);

  const auto sib4 = unpack_sib(msgs[1]);
  ASSERT_TRUE(sib4.sib4().inter_freq_carrier_freq_list_v1800.is_present());
  const auto& nr_ext = *sib4.sib4().inter_freq_carrier_freq_list_v1800;
  ASSERT_EQ(nr_ext.size(), 2);
  EXPECT_EQ(nr_ext[0].tn_area_id_list_r18.size(), 0);
  EXPECT_EQ(std::vector<uint8_t>(nr_ext[1].tn_area_id_list_r18.begin(), nr_ext[1].tn_area_id_list_r18.end()),
            (std::vector<uint8_t>{1, 7}));

  const auto sib5 = unpack_sib(msgs[2]);
  ASSERT_TRUE(sib5.sib5().carrier_freq_list_eutra_v1800.is_present());
  const auto& eutra_ext = *sib5.sib5().carrier_freq_list_eutra_v1800;
  ASSERT_EQ(eutra_ext.size(), 2);
  EXPECT_EQ(std::vector<uint8_t>(eutra_ext[0].tn_area_id_list_r18.begin(), eutra_ext[0].tn_area_id_list_r18.end()),
            (std::vector<uint8_t>{7}));
  EXPECT_EQ(eutra_ext[1].tn_area_id_list_r18.size(), 0);
}

TEST(sib25_test, sib4_and_sib5_without_tn_area_ids_have_no_v1800_list)
{
  sib4_info sib4;
  sib4.inter_freq_carrier_freq_list = {make_nr_freq(649632, {})};
  sib5_info sib5;
  sib5.t_reselection_eutra     = t_reselection_t{1};
  sib5.carrier_freq_list_eutra = {make_eutra_freq(1575, {})};
  const auto msgs              = asn1_packer::pack_all_bcch_dl_sch_msgs(make_cell_config(sib4, sib5));
  ASSERT_EQ(msgs.size(), 4);

  EXPECT_FALSE(unpack_sib(msgs[1]).sib4().inter_freq_carrier_freq_list_v1800.is_present());
  EXPECT_FALSE(unpack_sib(msgs[2]).sib5().carrier_freq_list_eutra_v1800.is_present());
}
