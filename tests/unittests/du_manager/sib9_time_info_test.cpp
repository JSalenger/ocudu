// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "lib/du/du_high/du_manager/converters/asn1_sys_info_packer.h"
#include "lib/du/du_high/sib9_time_updater.h"
#include "ocudu/asn1/rrc_nr/bcch_dl_sch_msg.h"
#include "ocudu/asn1/rrc_nr/sys_info.h"
#include "ocudu/du/du_cell_config_helpers.h"
#include "ocudu/pcap/mac_pcap.h"
#include "ocudu/ran/sib/sib9_time_info.h"
#include <gtest/gtest.h>

using namespace ocudu;
using namespace odu;

// Global variables for PCAP support, required by du_manager_converters.
bool             g_enable_pcap = false;
ocudu::mac_pcap* g_pcap        = nullptr;

TEST(sib9_time_info_test, time_info_utc_counts_10ms_units_since_1900)
{
  // The Unix epoch is 2208988800 s after 1900-01-01.
  EXPECT_EQ(to_sib9_time_info_utc(std::chrono::system_clock::time_point{}), 220898880000ULL);
  EXPECT_EQ(to_sib9_time_info_utc(std::chrono::system_clock::time_point{std::chrono::milliseconds(1234)}),
            220898880000ULL + 123);
}

TEST(sib9_time_info_test, sib9_survives_pack_and_unpack)
{
  sib9_info cfg;
  cfg.day_light_saving_time_hours = 1;
  cfg.leap_seconds                = 18;
  cfg.local_time_offset           = std::chrono::minutes(-300);

  byte_buffer                        buf = asn1_packer::pack_sib9_si_message(cfg, 300000000123ULL);
  asn1::cbit_ref                     bref{buf};
  asn1::rrc_nr::bcch_dl_sch_msg_s    msg;
  ASSERT_EQ(asn1::unpack(msg, bref), asn1::OCUDUASN_SUCCESS);

  const auto& ies = msg.msg.c1().sys_info().crit_exts.sys_info();
  ASSERT_EQ(ies.sib_type_and_info.size(), 1);
  const auto& sib9 = ies.sib_type_and_info[0].sib9();
  ASSERT_TRUE(sib9.time_info_present);
  EXPECT_EQ(sib9.time_info.time_info_utc, 300000000123ULL);
  ASSERT_TRUE(sib9.time_info.day_light_saving_time_present);
  EXPECT_EQ(sib9.time_info.day_light_saving_time.to_number(), 1);
  ASSERT_TRUE(sib9.time_info.leap_seconds_present);
  EXPECT_EQ(sib9.time_info.leap_seconds, 18);
  ASSERT_TRUE(sib9.time_info.local_time_offset_present);
  EXPECT_EQ(sib9.time_info.local_time_offset, -20);
}

TEST(sib9_time_info_test, optional_fields_are_omitted_by_default)
{
  byte_buffer                     buf = asn1_packer::pack_sib9_si_message(sib9_info{}, 42);
  asn1::cbit_ref                  bref{buf};
  asn1::rrc_nr::bcch_dl_sch_msg_s msg;
  ASSERT_EQ(asn1::unpack(msg, bref), asn1::OCUDUASN_SUCCESS);

  const auto& sib9 = msg.msg.c1().sys_info().crit_exts.sys_info().sib_type_and_info[0].sib9();
  EXPECT_FALSE(sib9.time_info.day_light_saving_time_present);
  EXPECT_FALSE(sib9.time_info.leap_seconds_present);
  EXPECT_FALSE(sib9.time_info.local_time_offset_present);
}

TEST(sib9_time_info_test, sib9_is_listed_in_scheduling_info_list_of_sib1)
{
  du_cell_config cell_cfg = config_helpers::make_default_du_cell_config();
  cell_cfg.si.si_config.emplace();
  cell_cfg.si.si_config->si_window_len_slots = 10;
  cell_cfg.si.si_config->si_sched_info.push_back(si_message_sched_info{{sib_type::sib9}, 32});
  cell_cfg.si.si_config->sibs.push_back(sib_type_info{sib9_info{}, value_tag_t{0}});

  byte_buffer          buf = asn1_packer::pack_sib1(cell_cfg);
  asn1::cbit_ref       bref{buf};
  asn1::rrc_nr::sib1_s sib1;
  ASSERT_EQ(asn1::unpack(sib1, bref), asn1::OCUDUASN_SUCCESS);

  ASSERT_TRUE(sib1.si_sched_info_present);
  ASSERT_EQ(sib1.si_sched_info.sched_info_list.size(), 1);
  ASSERT_EQ(sib1.si_sched_info.sched_info_list[0].sib_map_info.size(), 1);
  EXPECT_EQ(sib1.si_sched_info.sched_info_list[0].sib_map_info[0].type.value,
            asn1::rrc_nr::sib_type_info_s::type_opts::sib_type9);
}

TEST(sib9_time_info_test, first_si_message_window_starts_in_slot_zero_of_its_period)
{
  // 30 kHz SCS: 20 slots per radio frame. Period of 16 frames, window length of 10 slots, first SI message.
  slot_point cur(subcarrier_spacing::kHz30, 5, 3);
  slot_point start = next_si_window_start(cur, 16, 10, 1);
  EXPECT_EQ(start.sfn() % 16, 0);
  EXPECT_EQ(start.slot_index(), 0);
  EXPECT_GE(start, cur);
  EXPECT_LT(start - cur, 16 * 20);
}

TEST(sib9_time_info_test, second_si_message_window_follows_the_first)
{
  // Window length of 10 slots at 20 slots per frame: the second window starts in the second half of frame 0.
  slot_point cur(subcarrier_spacing::kHz30, 0, 0);
  slot_point start = next_si_window_start(cur, 8, 10, 2);
  EXPECT_EQ(start.sfn() % 8, 0);
  EXPECT_EQ(start.slot_index(), 10);
}

TEST(sib9_time_info_test, window_start_at_min_slot_is_kept)
{
  slot_point cur(subcarrier_spacing::kHz15, 16, 0);
  EXPECT_EQ(next_si_window_start(cur, 16, 10, 1), cur);
}

TEST(sib9_time_info_test, boundary_time_is_the_frame_boundary_at_or_after_the_window_end)
{
  const auto t0 = std::chrono::system_clock::time_point{std::chrono::seconds(1000)};
  // 15 kHz: 10 slots per frame, 1 ms each. Window of 5 slots starting at slot 0 of frame 4 ends mid-frame: the boundary
  // is the start of frame 5, 10 ms after the window start.
  slot_point ref(subcarrier_spacing::kHz15, 0, 0);
  slot_point win(subcarrier_spacing::kHz15, 4, 0);
  auto       tp = si_window_end_frame_boundary_time(win, 5, ref, t0);
  EXPECT_EQ(std::chrono::duration_cast<std::chrono::milliseconds>(tp - t0).count(), 50);

  // A window that ends exactly on a frame boundary keeps that boundary.
  tp = si_window_end_frame_boundary_time(win, 10, ref, t0);
  EXPECT_EQ(std::chrono::duration_cast<std::chrono::milliseconds>(tp - t0).count(), 50);
}
