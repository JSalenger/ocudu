// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief End to end test of the release 16 and 17 SIBs: from a YAML configuration file to the packed SI messages.

#include "apps/units/flexible_o_du/o_du_high/du_high/du_high_config_cli11_schema.h"
#include "apps/units/flexible_o_du/o_du_high/du_high/du_high_config_translators.h"
#include "apps/units/flexible_o_du/o_du_high/du_high/du_high_config_validator.h"
#include "lib/du/du_high/du_manager/converters/asn1_sys_info_packer.h"
#include "ocudu/asn1/rrc_nr/bcch_dl_sch_msg.h"
#include "ocudu/asn1/rrc_nr/sys_info.h"
#include "ocudu/pcap/mac_pcap.h"
#include "ocudu/support/config_parsers.h"
#include <fstream>
#include <gtest/gtest.h>
#include <sstream>
#include <yaml-cpp/yaml.h>

#ifndef CONFIGS_DIR
#error "CONFIGS_DIR must be defined"
#endif

// Global variables for PCAP support, required by du_manager_converters.
bool             g_enable_pcap = false;
ocudu::mac_pcap* g_pcap        = nullptr;

using namespace ocudu;

namespace {

std::string read_file(const std::string& path)
{
  std::ifstream     in(path);
  std::stringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

/// Parses a cell configuration from a YAML text, as the application does.
struct parsed_config {
  explicit parsed_config(const std::string& cell_yaml)
  {
    // The SIB example only holds the SIB part of the cell, so the rest comes from the example RF configuration.
    const std::string base_path = std::string(CONFIGS_DIR) + "/du_rf_b200_tdd_n78_20mhz.yml";
    YAML::Node        base      = YAML::Load(read_file(base_path));
    YAML::Node        sib       = YAML::Load(cell_yaml)["cell_cfg"]["sib"];
    base["cell_cfg"]["sib"]     = sib;
    YAML::Node cell_only;
    cell_only["cell_cfg"] = base["cell_cfg"];

    file_path = "/tmp/du_high_sib_r16_r17_e2e_XXXXXX";
    int fd    = ::mkstemp(file_path.data());
    report_fatal_error_if_not(fd != -1, "Failed to create the temporary config file");
    ::close(fd);
    std::ofstream{file_path} << YAML::Dump(cell_only);

    app.config_formatter(create_yaml_config_parser());
    app.allow_config_extras(CLI::config_extras_mode::error);
    std::string cfg_path;
    app.set_config("-c,", cfg_path, "Read config from file", false);
    configure_cli11_with_du_high_config_schema(app, parsed_cfg);
    const std::vector<const char*> argv = {"du_high_sib_r16_r17_e2e_test", "-c", file_path.c_str()};
    app.parse(static_cast<int>(argv.size()), argv.data());
    autoderive_du_high_parameters_after_parsing(parsed_cfg.config);
  }
  ~parsed_config() { ::remove(file_path.c_str()); }

  CLI::App              app{"du_high_sib_r16_r17_e2e_test"};
  du_high_parsed_config parsed_cfg;
  std::string           file_path;
};

} // namespace

TEST(du_high_sib_r16_r17_e2e_test, example_config_broadcasts_every_sib)
{
  parsed_config cfg(read_file(std::string(CONFIGS_DIR) + "/sib_r16_r17.yml"));
  ASSERT_TRUE(validate_du_high_config(cfg.parsed_cfg.config));

  auto cells = generate_du_cell_config(cfg.parsed_cfg.config);
  ASSERT_EQ(cells.size(), 1U);

  // SIB1 plus one SI message per SIB of the example.
  auto msgs = odu::asn1_packer::pack_all_bcch_dl_sch_msgs(cells[0]);
  ASSERT_EQ(msgs.size(), 10U);

  // SIB1 lists six SI messages in schedulingInfoList and three in schedulingInfoList2.
  asn1::rrc_nr::bcch_dl_sch_msg_s sib1_msg;
  asn1::cbit_ref                  bref{msgs[0].front()};
  ASSERT_EQ(asn1::unpack(sib1_msg, bref), asn1::OCUDUASN_SUCCESS);
  const auto& sib1 = sib1_msg.msg.c1().sib_type1();
  ASSERT_TRUE(sib1.si_sched_info_present);
  EXPECT_EQ(sib1.si_sched_info.sched_info_list.size(), 6U);
  ASSERT_TRUE(sib1.non_crit_ext_present);
  const auto& list2 = sib1.non_crit_ext.non_crit_ext.non_crit_ext.si_sched_info_v1700.sched_info_list2_r17;
  ASSERT_EQ(list2.size(), 3U);
  EXPECT_EQ(list2[0].si_win_position_r17, 7);
  EXPECT_EQ(list2[2].si_win_position_r17, 9);

  using types                                = asn1::rrc_nr::sys_info_ies_s::sib_type_and_info_l_item_c_::types_opts;
  const std::vector<types::options> expected = {types::sib2,
                                                types::sib10_v1610,
                                                types::sib11_v1610,
                                                types::sib12_v1610,
                                                types::sib13_v1610,
                                                types::sib14_v1610,
                                                types::sib15_v1700,
                                                types::sib17_v1700,
                                                types::sib18_v1700};
  for (unsigned i = 0; i != expected.size(); ++i) {
    asn1::rrc_nr::bcch_dl_sch_msg_s msg;
    asn1::cbit_ref                  si_bref{msgs[i + 1].front()};
    ASSERT_EQ(asn1::unpack(msg, si_bref), asn1::OCUDUASN_SUCCESS) << "SI message " << i;
    EXPECT_EQ(msg.msg.c1().sys_info().crit_exts.sys_info().sib_type_and_info[0].type().value, expected[i]);
  }

  // Check some of the content that went through the parser.
  asn1::rrc_nr::bcch_dl_sch_msg_s sib10_msg;
  asn1::cbit_ref                  sib10_bref{msgs[2].front()};
  ASSERT_EQ(asn1::unpack(sib10_msg, sib10_bref), asn1::OCUDUASN_SUCCESS);
  const auto& sib10 = sib10_msg.msg.c1().sys_info().crit_exts.sys_info().sib_type_and_info[0].sib10_v1610();
  ASSERT_EQ(sib10.hrnn_list_r16.size(), 1U);
  EXPECT_EQ(sib10.hrnn_list_r16[0].hrnn_r16.size(), std::string("Homelab 5G").size());

  asn1::rrc_nr::bcch_dl_sch_msg_s sib13_msg;
  asn1::cbit_ref                  sib13_bref{msgs[5].front()};
  ASSERT_EQ(asn1::unpack(sib13_msg, sib13_bref), asn1::OCUDUASN_SUCCESS);
  const auto& sib13 = sib13_msg.msg.c1().sys_info().crit_exts.sys_info().sib_type_and_info[0].sib13_v1610();
  EXPECT_EQ(sib13.sl_v2x_cfg_common_r16.size(), 4U);
  EXPECT_EQ(sib13.dummy.size(), 2U);
  EXPECT_EQ(sib13.tdd_cfg_r16.size(), 1U);

  asn1::rrc_nr::bcch_dl_sch_msg_s sib14_msg;
  asn1::cbit_ref                  sib14_bref{msgs[6].front()};
  ASSERT_EQ(asn1::unpack(sib14_msg, sib14_bref), asn1::OCUDUASN_SUCCESS);
  const auto& sib14 = sib14_msg.msg.c1().sys_info().crit_exts.sys_info().sib_type_and_info[0].sib14_v1610();
  EXPECT_EQ(sib14.sl_v2x_cfg_common_ext_r16.size(), 3U);

  asn1::rrc_nr::bcch_dl_sch_msg_s sib18_msg;
  asn1::cbit_ref                  sib18_bref{msgs[9].front()};
  ASSERT_EQ(asn1::unpack(sib18_msg, sib18_bref), asn1::OCUDUASN_SUCCESS);
  const auto& sib18 = sib18_msg.msg.c1().sys_info().crit_exts.sys_info().sib_type_and_info[0].sib18_v1700();
  ASSERT_EQ(sib18.gin_elem_list_r17.size(), 1U);
  EXPECT_EQ(sib18.gin_elem_list_r17[0].nid_list_r17.size(), 2U);
}

TEST(du_high_sib_r16_r17_e2e_test, sib_is_not_broadcast_unless_scheduled)
{
  parsed_config cfg(R"(
cell_cfg:
  sib:
    si_window_length: 40
    si_sched_info:
      - si_period: 64
        sib_mapping: 2
    sib2:
      q_hyst: 3
      thresh_serving_low_p: 0
      cell_reselection_priority: 6
      q_rx_lev_min: -70
      s_intra_search_p: 62
      t_reselection_nr: 1
    sib10:
      hrnn_list: ["unused"]
)");
  ASSERT_TRUE(validate_du_high_config(cfg.parsed_cfg.config));
  auto cells = generate_du_cell_config(cfg.parsed_cfg.config);
  EXPECT_EQ(odu::asn1_packer::pack_all_bcch_dl_sch_msgs(cells[0]).size(), 2U);
}

TEST(du_high_sib_r16_r17_e2e_test, scheduled_sib_without_config_block_is_rejected)
{
  parsed_config cfg(R"(
cell_cfg:
  sib:
    si_window_length: 40
    si_sched_info:
      - si_period: 64
        sib_mapping: 10
)");
  EXPECT_FALSE(validate_du_high_config(cfg.parsed_cfg.config));
}

TEST(du_high_sib_r16_r17_e2e_test, invalid_sib_values_are_rejected)
{
  parsed_config bad_plmn(R"(
cell_cfg:
  sib:
    sib15:
      common_plmns_with_disaster_condition: ["abc"]
)");
  EXPECT_FALSE(validate_du_high_config(bad_plmn.parsed_cfg.config));

  parsed_config bad_nid(R"(
cell_cfg:
  sib:
    sib18:
      gin_elem_list:
        - plmn: "00101"
          nids: [17592186044416]
)");
  EXPECT_FALSE(validate_du_high_config(bad_nid.parsed_cfg.config));

  parsed_config bad_container(R"(
cell_cfg:
  sib:
    sib12:
      container: "abc"
)");
  EXPECT_FALSE(validate_du_high_config(bad_container.parsed_cfg.config));

  parsed_config bad_sib13(R"(
cell_cfg:
  sib:
    sib13:
      sl_v2x_cfg_common: "0a0"
      sib26: "1a"
      tdd_cfg: "2a"
)");
  EXPECT_FALSE(validate_du_high_config(bad_sib13.parsed_cfg.config));
}
