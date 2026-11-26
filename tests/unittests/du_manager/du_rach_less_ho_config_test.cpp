// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Unit tests of the RACH-less handover decision of the DU and of the handover command that carries it.

#include "lib/du/du_high/du_manager/converters/asn1_rrc_config_helpers.h"
#include "lib/du/du_high/du_manager/ran_resource_management/du_ran_resource_manager_impl.h"
#include "ocudu/adt/format.h"
#include "ocudu/asn1/rrc_nr/cell_group_config.h"
#include "ocudu/asn1/rrc_nr/rrc_nr.h"
#include "ocudu/asn1/rrc_nr/ue_cap.h"
#include "ocudu/du/du_cell_config_helpers.h"
#include "ocudu/du/du_high/du_qos_config_helpers.h"
#include <gtest/gtest.h>

using namespace ocudu;
using namespace odu;

namespace {

/// RACH-less handover configuration of the target cell.
enum class cell_type { terrestrial, ntn_without_rach_less_ho, ntn_with_rach_less_ho };

/// Parameters of a handover into the cell.
struct rach_less_ho_test_params {
  cell_type cell;
  /// Whether the UE advertises rach-LessHandoverDG-r18 for the band of the cell.
  bool ue_supports_dg;
};

} // namespace

/// Builds a DU cell with the given RACH-less handover configuration.
static du_cell_config create_du_cell_config(const cell_config_builder_params& params, cell_type type)
{
  du_cell_config cell = config_helpers::make_default_du_cell_config(params);
  if (type == cell_type::terrestrial) {
    return cell;
  }

  ntn_cell_params ntn;
  ntn.ntn_cfg.cell_specific_koffset = std::chrono::milliseconds{16};
  if (type == cell_type::ntn_with_rach_less_ho) {
    // Grant parameters away from their defaults, to check that they reach the UE.
    ntn.rach_less_ho = rach_less_ho_config{
        .target_nta = rach_less_ho_nta::zero, .min_grant_period = std::chrono::milliseconds{10}, .grant_size = 64};
  }
  cell.ran.ntn_params = ntn;
  return cell;
}

/// Packs a HandoverPreparationInformation with the UE NR capabilities of a Release 18 UE.
static byte_buffer make_ho_prep_info(nr_band band, bool rach_less_ho_dg)
{
  using namespace asn1::rrc_nr;

  ue_nr_cap_s ue_cap;
  ue_cap.access_stratum_release.value                    = access_stratum_release_opts::rel18;
  ue_cap.pdcp_params.max_num_rohc_context_sessions.value = pdcp_params_s::max_num_rohc_context_sessions_opts::cs2;
  band_nr_s band_cap;
  band_cap.band_nr                     = static_cast<uint16_t>(band);
  band_cap.rach_less_ho_dg_r18_present = rach_less_ho_dg;
  ue_cap.rf_params.supported_band_list_nr.push_back(band_cap);

  byte_buffer cap_container;
  {
    asn1::bit_ref bref{cap_container};
    report_fatal_error_if_not(asn1::pack(bref, ue_cap) == asn1::OCUDUASN_SUCCESS, "Failed to pack UE capabilities");
  }

  ho_prep_info_s ho_prep;
  auto&          cap_list = ho_prep.crit_exts.set_c1().set_ho_prep_info().ue_cap_rat_list;
  cap_list.resize(1);
  cap_list[0].rat_type             = rat_type_opts::nr;
  cap_list[0].ue_cap_rat_container = std::move(cap_container);

  byte_buffer   packed;
  asn1::bit_ref bref{packed};
  report_fatal_error_if_not(asn1::pack(bref, ho_prep) == asn1::OCUDUASN_SUCCESS, "Failed to pack HO preparation");
  return packed;
}

namespace {

class du_rach_less_ho_config_tester : public ::testing::TestWithParam<rach_less_ho_test_params>
{
protected:
  du_rach_less_ho_config_tester() :
    cell_cfg_list({create_du_cell_config(params, GetParam().cell)}),
    qos_cfg_list(config_helpers::make_default_du_qos_config_list(/* warn_on_drop */ true, 1000)),
    res_mng(cell_cfg_list,
            scheduler_expert_config{.ue = {.max_pucchs_per_slot = 31}},
            srb_cfg_list,
            qos_cfg_list,
            dummy_test_mode_cfg)
  {
    // A UE handed over into the cell has no TC-RNTI, so it gets a CFRA preamble at creation.
    auto result = res_mng.create_ue_resource_configurator(ue_idx, to_du_cell_index(0), /*has_tc_rnti=*/false);
    report_fatal_error_if_not(result.has_value(), "Failed to create UE resources");
    ue_res.emplace(std::move(result.value()));
  }

  /// Applies the UE configuration of a handover into the cell.
  const du_ue_resource_config& handover_ue()
  {
    f1ap_ue_context_update_request req;
    req.ue_index = ue_idx;
    req.srbs_to_setup.push_back(srb_id_t::srb1);
    req.ho_prep_info = make_ho_prep_info(cell_band(), GetParam().ue_supports_dg);

    const du_ue_resource_update_response resp = ue_res->update(to_du_cell_index(0), req, nullptr, nullptr);
    report_fatal_error_if_not(not resp.failed(), "UE configuration failed");
    return ue_res->value();
  }

  /// Builds the reconfigurationWithSync of the handover command.
  asn1::rrc_nr::recfg_with_sync_s make_recfg_with_sync(const du_ue_resource_config& ue_cfg) const
  {
    asn1::rrc_nr::recfg_with_sync_s out;
    calculate_reconfig_with_sync_diff(out, cell_cfg_list[0], ue_cfg, to_rnti(0x4601));
    return out;
  }

  nr_band cell_band() const { return cell_cfg_list[0].ran.dl_carrier.band; }

  bool expects_rach_less_ho() const
  {
    return GetParam().cell == cell_type::ntn_with_rach_less_ho and GetParam().ue_supports_dg;
  }

  static constexpr du_ue_index_t ue_idx = to_du_ue_index(0);

  cell_config_builder_params                  params{};
  du_test_mode_config                         dummy_test_mode_cfg{};
  std::vector<du_cell_config>                 cell_cfg_list;
  std::map<srb_id_t, du_srb_config>           srb_cfg_list;
  std::map<five_qi_t, du_qos_config>          qos_cfg_list;
  du_ran_resource_manager_impl                res_mng;
  std::optional<ue_ran_resource_configurator> ue_res;
};

} // namespace

TEST_P(du_rach_less_ho_config_tester, rach_less_ho_requires_both_the_cell_and_the_ue)
{
  const du_ue_resource_config& ue_cfg = handover_ue();

  ASSERT_EQ(ue_cfg.rach_less_ho.has_value(), expects_rach_less_ho());
  if (expects_rach_less_ho()) {
    ASSERT_EQ(ue_cfg.rach_less_ho->target_nta, rach_less_ho_nta::zero);
    ASSERT_EQ(ue_cfg.rach_less_ho->min_grant_period, std::chrono::milliseconds{10});
    ASSERT_EQ(ue_cfg.rach_less_ho->grant_size, 64U);
  }
}

TEST_P(du_rach_less_ho_config_tester, handover_command_carries_either_rach_less_ho_or_cfra)
{
  const du_ue_resource_config&          ue_cfg = handover_ue();
  const asn1::rrc_nr::recfg_with_sync_s recfg  = make_recfg_with_sync(ue_cfg);

  if (not expects_rach_less_ho()) {
    // The handover is the same as without the feature: CFRA, and no rach-LessHO-r18.
    ASSERT_FALSE(recfg.rach_less_ho_r18.is_present());
    ASSERT_EQ(recfg.rach_cfg_ded_present, ue_cfg.cfra.has_value());
    return;
  }

  // The CFRA preamble stays reserved until the configuration is applied, but it is not signalled.
  ASSERT_FALSE(recfg.rach_cfg_ded_present);
  ASSERT_TRUE(recfg.rach_less_ho_r18.is_present());
  const asn1::rrc_nr::rach_less_ho_r18_s& rach_less_ho = *recfg.rach_less_ho_r18;
  // targetNTA-r18 is mandatory when rach-LessHO-r18 is present, as per TS 38.331.
  ASSERT_TRUE(rach_less_ho.target_nta_r18_present);
  ASSERT_EQ(rach_less_ho.target_nta_r18.value, asn1::rrc_nr::rach_less_ho_r18_s::target_nta_r18_opts::zero);
  // An NTN cell indicates the beam by its SSB.
  ASSERT_TRUE(rach_less_ho.beam_ind_r18_present);
  ASSERT_EQ(rach_less_ho.beam_ind_r18.type().value,
            asn1::rrc_nr::rach_less_ho_r18_s::beam_ind_r18_c_::types_opts::ssb_idx_r18);
  ASSERT_EQ(rach_less_ho.beam_ind_r18.ssb_idx_r18(),
            cell_cfg_list[0].ran.ssb_cfg.ssb_beams.transmitted_indexes().front());
}

TEST_P(du_rach_less_ho_config_tester, handover_command_survives_a_pack_unpack_round_trip)
{
  const asn1::rrc_nr::recfg_with_sync_s recfg = make_recfg_with_sync(handover_ue());

  byte_buffer buf;
  {
    asn1::bit_ref bref{buf};
    ASSERT_EQ(asn1::pack(bref, recfg), asn1::OCUDUASN_SUCCESS);
  }
  asn1::rrc_nr::recfg_with_sync_s decoded;
  asn1::cbit_ref                  bref{buf};
  ASSERT_EQ(asn1::unpack(decoded, bref), asn1::OCUDUASN_SUCCESS);

  ASSERT_EQ(decoded.rach_less_ho_r18.is_present(), recfg.rach_less_ho_r18.is_present());
  ASSERT_EQ(decoded.rach_cfg_ded_present, recfg.rach_cfg_ded_present);
  if (decoded.rach_less_ho_r18.is_present()) {
    ASSERT_EQ(decoded.rach_less_ho_r18->target_nta_r18.value, recfg.rach_less_ho_r18->target_nta_r18.value);
    ASSERT_EQ(decoded.rach_less_ho_r18->beam_ind_r18.ssb_idx_r18(), recfg.rach_less_ho_r18->beam_ind_r18.ssb_idx_r18());
  }
}

TEST_P(du_rach_less_ho_config_tester, rach_less_ho_is_kept_by_reconfigurations_without_handover_preparation)
{
  handover_ue();

  // A later reconfiguration before the UE arrives must not change how the UE accesses the cell.
  f1ap_ue_context_update_request req;
  req.ue_index                              = ue_idx;
  const du_ue_resource_update_response resp = ue_res->update(to_du_cell_index(0), req, nullptr, nullptr);
  ASSERT_FALSE(resp.failed());
  ASSERT_EQ(ue_res->value().rach_less_ho.has_value(), expects_rach_less_ho());
}

INSTANTIATE_TEST_SUITE_P(du_rach_less_ho_config,
                         du_rach_less_ho_config_tester,
                         ::testing::Values(rach_less_ho_test_params{cell_type::terrestrial, true},
                                           rach_less_ho_test_params{cell_type::ntn_without_rach_less_ho, true},
                                           rach_less_ho_test_params{cell_type::ntn_with_rach_less_ho, false},
                                           rach_less_ho_test_params{cell_type::ntn_with_rach_less_ho, true}));
