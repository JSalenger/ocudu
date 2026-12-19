// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "lib/cu_cp/pdu_session_notify_builder.h"
#include "lib/cu_cp/routines/pdu_session_routine_helpers.h"
#include <gtest/gtest.h>

using namespace ocudu;
using namespace ocucp;

namespace {

const ngap_cause_t test_cause = ngap_cause_radio_network_t::release_due_to_ngran_generated_reason;

/// Adds a DRB that carries the given QoS flows to the PDU session of the UP context.
void add_drb(up_context& ctx, pdu_session_id_t psi, drb_id_t drb_id, std::initializer_list<unsigned> qfis)
{
  if (ctx.pdu_sessions.count(psi) == 0) {
    ctx.pdu_sessions.emplace(psi, up_pdu_session_context{psi, pdu_session_type_t::ipv4, up_transport_layer_info{}});
  }
  up_drb_context drb;
  drb.drb_id         = drb_id;
  drb.pdu_session_id = psi;
  for (unsigned qfi : qfis) {
    up_qos_flow_context flow;
    flow.qfi = uint_to_qos_flow_id(qfi);
    drb.qos_flows.emplace(flow.qfi, flow);
    ctx.qos_flow_map.emplace(flow.qfi, drb_id);
  }
  ctx.pdu_sessions.at(psi).drbs.emplace(drb_id, drb);
  ctx.drb_map.emplace(drb_id, psi);
}

/// UP context with PDU session 1 (DRB 1 with QFI 1, DRB 2 with QFI 2 and 3) and PDU session 2 (DRB 3 with QFI 1).
up_context make_up_context()
{
  up_context ctx;
  add_drb(ctx, uint_to_pdu_session_id(1), uint_to_drb_id(1), {1});
  add_drb(ctx, uint_to_pdu_session_id(1), uint_to_drb_id(2), {2, 3});
  add_drb(ctx, uint_to_pdu_session_id(2), uint_to_drb_id(3), {1});
  return ctx;
}

e1ap_bearer_context_modification_required make_required()
{
  e1ap_bearer_context_modification_required required;
  required.ue_index = uint_to_ue_index(3);
  return required;
}

} // namespace

TEST(pdu_session_notify_builder_test, removed_drb_is_reported_as_its_released_qos_flows)
{
  auto required = make_required();
  required.drbs_to_remove.push_back({uint_to_pdu_session_id(1), uint_to_drb_id(2), cause_misc_t::unspecified});

  ngap_pdu_session_resource_notify notify = build_pdu_session_resource_notify(make_up_context(), required, test_cause);

  EXPECT_EQ(notify.ue_index, uint_to_ue_index(3));
  EXPECT_TRUE(notify.released_items.empty());
  ASSERT_EQ(notify.notify_items.size(), 1);
  EXPECT_EQ(notify.notify_items[0].pdu_session_id, uint_to_pdu_session_id(1));
  ASSERT_EQ(notify.notify_items[0].released_qos_flows.size(), 2);
  EXPECT_EQ(notify.notify_items[0].released_qos_flows[0].qos_flow_id, uint_to_qos_flow_id(2));
  EXPECT_EQ(notify.notify_items[0].released_qos_flows[1].qos_flow_id, uint_to_qos_flow_id(3));
  EXPECT_EQ(notify.notify_items[0].released_qos_flows[0].cause, test_cause);
}

TEST(pdu_session_notify_builder_test, pdu_session_that_loses_all_drbs_is_reported_as_released)
{
  auto required = make_required();
  required.drbs_to_remove.push_back({uint_to_pdu_session_id(1), uint_to_drb_id(1), cause_misc_t::unspecified});
  required.drbs_to_remove.push_back({uint_to_pdu_session_id(1), uint_to_drb_id(2), cause_misc_t::unspecified});

  ngap_pdu_session_resource_notify notify = build_pdu_session_resource_notify(make_up_context(), required, test_cause);

  EXPECT_TRUE(notify.notify_items.empty());
  ASSERT_EQ(notify.released_items.size(), 1);
  EXPECT_EQ(notify.released_items[0].pdu_session_id, uint_to_pdu_session_id(1));
  EXPECT_EQ(notify.released_items[0].cause, test_cause);
}

TEST(pdu_session_notify_builder_test, requested_pdu_session_removal_is_reported_as_released)
{
  auto required = make_required();
  required.pdu_sessions_to_remove.push_back(uint_to_pdu_session_id(2));

  ngap_pdu_session_resource_notify notify = build_pdu_session_resource_notify(make_up_context(), required, test_cause);

  EXPECT_TRUE(notify.notify_items.empty());
  ASSERT_EQ(notify.released_items.size(), 1);
  EXPECT_EQ(notify.released_items[0].pdu_session_id, uint_to_pdu_session_id(2));
}

TEST(pdu_session_notify_builder_test, qos_flows_removed_from_a_drb_are_reported_if_the_drb_carries_them)
{
  auto required = make_required();
  required.drbs_to_modify.push_back({uint_to_pdu_session_id(1),
                                     uint_to_drb_id(2),
                                     {uint_to_qos_flow_id(3), uint_to_qos_flow_id(9)},
                                     cause_misc_t::unspecified});

  ngap_pdu_session_resource_notify notify = build_pdu_session_resource_notify(make_up_context(), required, test_cause);

  ASSERT_EQ(notify.notify_items.size(), 1);
  ASSERT_EQ(notify.notify_items[0].released_qos_flows.size(), 1);
  EXPECT_EQ(notify.notify_items[0].released_qos_flows[0].qos_flow_id, uint_to_qos_flow_id(3));
}

TEST(pdu_session_notify_builder_test, unknown_drbs_and_pdu_sessions_are_ignored)
{
  auto required = make_required();
  required.drbs_to_remove.push_back({uint_to_pdu_session_id(1), uint_to_drb_id(7), cause_misc_t::unspecified});
  required.drbs_to_remove.push_back({uint_to_pdu_session_id(9), uint_to_drb_id(1), cause_misc_t::unspecified});
  required.pdu_sessions_to_remove.push_back(uint_to_pdu_session_id(8));

  ngap_pdu_session_resource_notify notify = build_pdu_session_resource_notify(make_up_context(), required, test_cause);

  EXPECT_TRUE(notify.notify_items.empty());
  EXPECT_TRUE(notify.released_items.empty());
}

TEST(pdu_session_notify_builder_test, qos_flows_of_different_pdu_sessions_are_reported_separately)
{
  auto required = make_required();
  // DRB 2 keeps QoS flow 3, so PDU session 1 only reports QoS flow 2.
  required.drbs_to_modify.push_back(
      {uint_to_pdu_session_id(1), uint_to_drb_id(2), {uint_to_qos_flow_id(2)}, cause_misc_t::unspecified});
  // DRB 3 loses its only QoS flow, so PDU session 2 is released.
  required.drbs_to_modify.push_back(
      {uint_to_pdu_session_id(2), uint_to_drb_id(3), {uint_to_qos_flow_id(1)}, cause_misc_t::unspecified});

  ngap_pdu_session_resource_notify notify = build_pdu_session_resource_notify(make_up_context(), required, test_cause);

  ASSERT_EQ(notify.notify_items.size(), 1);
  EXPECT_EQ(notify.notify_items[0].pdu_session_id, uint_to_pdu_session_id(1));
  ASSERT_EQ(notify.notify_items[0].released_qos_flows.size(), 1);
  EXPECT_EQ(notify.notify_items[0].released_qos_flows[0].qos_flow_id, uint_to_qos_flow_id(2));
  ASSERT_EQ(notify.released_items.size(), 1);
  EXPECT_EQ(notify.released_items[0].pdu_session_id, uint_to_pdu_session_id(2));
}

TEST(pdu_session_notify_builder_test, plan_releases_drbs_that_lose_all_qos_flows_and_keeps_the_others)
{
  auto required = make_required();
  required.drbs_to_modify.push_back({uint_to_pdu_session_id(1),
                                     uint_to_drb_id(2),
                                     {uint_to_qos_flow_id(2), uint_to_qos_flow_id(3)},
                                     cause_misc_t::unspecified});
  required.drbs_to_modify.push_back({uint_to_pdu_session_id(2), uint_to_drb_id(3), {}, cause_misc_t::unspecified});

  cu_up_removal_plan plan = plan_cu_up_removal(make_up_context(), required);

  ASSERT_EQ(plan.drbs_to_release.size(), 1);
  EXPECT_EQ(plan.drbs_to_release.at(uint_to_pdu_session_id(1)), std::set<drb_id_t>{uint_to_drb_id(2)});
  EXPECT_TRUE(plan.released_sessions.empty());
}

TEST(pdu_session_notify_builder_test, plan_releases_all_drbs_of_a_removed_pdu_session)
{
  auto required = make_required();
  required.pdu_sessions_to_remove.push_back(uint_to_pdu_session_id(1));

  cu_up_removal_plan plan = plan_cu_up_removal(make_up_context(), required);

  EXPECT_EQ(plan.released_sessions, std::set<pdu_session_id_t>{uint_to_pdu_session_id(1)});
  EXPECT_EQ(plan.drbs_to_release.at(uint_to_pdu_session_id(1)),
            (std::set<drb_id_t>{uint_to_drb_id(1), uint_to_drb_id(2)}));
}

TEST(pdu_session_notify_builder_test, drb_notify_is_reported_for_all_qos_flows_of_the_drb)
{
  f1ap_drb_notify drb_notify;
  drb_notify.ue_index = uint_to_ue_index(3);
  drb_notify.drbs.push_back({uint_to_drb_id(2), false});
  drb_notify.drbs.push_back({uint_to_drb_id(3), true});

  ngap_pdu_session_resource_notify notify = build_qos_flow_notify(make_up_context(), drb_notify);

  EXPECT_EQ(notify.ue_index, uint_to_ue_index(3));
  EXPECT_TRUE(notify.released_items.empty());
  ASSERT_EQ(notify.notify_items.size(), 2);
  EXPECT_EQ(notify.notify_items[0].pdu_session_id, uint_to_pdu_session_id(1));
  ASSERT_EQ(notify.notify_items[0].notified_qos_flows.size(), 2);
  EXPECT_EQ(notify.notify_items[0].notified_qos_flows[0].qos_flow_id, uint_to_qos_flow_id(2));
  EXPECT_FALSE(notify.notify_items[0].notified_qos_flows[0].fulfilled);
  EXPECT_EQ(notify.notify_items[0].notified_qos_flows[1].qos_flow_id, uint_to_qos_flow_id(3));
  EXPECT_EQ(notify.notify_items[1].pdu_session_id, uint_to_pdu_session_id(2));
  ASSERT_EQ(notify.notify_items[1].notified_qos_flows.size(), 1);
  EXPECT_TRUE(notify.notify_items[1].notified_qos_flows[0].fulfilled);
}

TEST(pdu_session_notify_builder_test, drb_notify_for_unknown_drb_is_ignored)
{
  f1ap_drb_notify drb_notify;
  drb_notify.ue_index = uint_to_ue_index(3);
  drb_notify.drbs.push_back({uint_to_drb_id(9), false});

  EXPECT_TRUE(build_qos_flow_notify(make_up_context(), drb_notify).notify_items.empty());
}

TEST(pdu_session_notify_builder_test, plan_unmaps_qos_flows_from_a_drb_that_keeps_other_flows)
{
  auto required = make_required();
  required.drbs_to_modify.push_back(
      {uint_to_pdu_session_id(1), uint_to_drb_id(2), {uint_to_qos_flow_id(3)}, cause_misc_t::unspecified});

  cu_up_removal_plan plan = plan_cu_up_removal(make_up_context(), required);

  EXPECT_TRUE(plan.drbs_to_release.empty());
  ASSERT_EQ(plan.flows_to_unmap.size(), 1);
  EXPECT_EQ(plan.flows_to_unmap.at(uint_to_pdu_session_id(1)).at(uint_to_drb_id(2)),
            std::set<qos_flow_id_t>{uint_to_qos_flow_id(3)});
}

TEST(pdu_session_notify_builder_test, plan_does_not_unmap_qos_flows_from_a_drb_that_is_released)
{
  auto required = make_required();
  required.drbs_to_modify.push_back(
      {uint_to_pdu_session_id(1), uint_to_drb_id(2), {uint_to_qos_flow_id(3)}, cause_misc_t::unspecified});
  required.drbs_to_remove.push_back({uint_to_pdu_session_id(1), uint_to_drb_id(2), cause_misc_t::unspecified});

  cu_up_removal_plan plan = plan_cu_up_removal(make_up_context(), required);

  EXPECT_EQ(plan.drbs_to_release.at(uint_to_pdu_session_id(1)), std::set<drb_id_t>{uint_to_drb_id(2)});
  EXPECT_TRUE(plan.flows_to_unmap.empty());
}

TEST(pdu_session_notify_builder_test, rrc_reconfiguration_for_unmapped_qos_flows_releases_them_in_the_sdap_config)
{
  // DRB 2 of PDU session 1 stays and loses QoS flow 3.
  up_context                    up_ctx = make_up_context();
  up_pdu_session_context_update update{uint_to_pdu_session_id(1), pdu_session_type_t::ipv4, up_transport_layer_info{}};
  up_drb_context                drb_ctx = up_ctx.pdu_sessions.at(uint_to_pdu_session_id(1)).drbs.at(uint_to_drb_id(2));
  drb_ctx.sdap_cfg.mapped_qos_flows_to_add.clear();
  drb_ctx.sdap_cfg.mapped_qos_flows_to_release = {uint_to_qos_flow_id(3)};
  update.drb_to_modify.emplace(uint_to_drb_id(2), drb_ctx);
  std::map<pdu_session_id_t, up_pdu_session_context_update> to_modify;
  to_modify.emplace(uint_to_pdu_session_id(1), update);

  rrc_reconfiguration_procedure_request rrc_reconfig_args;
  ASSERT_TRUE(fill_rrc_reconfig_args(rrc_reconfig_args,
                                     {},
                                     to_modify,
                                     {},
                                     f1ap_du_to_cu_rrc_info{},
                                     {},
                                     std::nullopt,
                                     false,
                                     false,
                                     std::nullopt,
                                     {},
                                     std::nullopt,
                                     ocudulog::fetch_basic_logger("TEST")));

  ASSERT_TRUE(rrc_reconfig_args.radio_bearer_cfg.has_value());
  const auto& drbs = rrc_reconfig_args.radio_bearer_cfg->drb_to_add_mod_list;
  ASSERT_EQ(drbs.size(), 1);
  const auto& drb = drbs[uint_to_drb_id(2)];
  ASSERT_TRUE(drb.cn_assoc.has_value());
  ASSERT_TRUE(drb.cn_assoc->sdap_cfg.has_value());
  EXPECT_TRUE(drb.cn_assoc->sdap_cfg->mapped_qos_flows_to_add.empty());
  ASSERT_EQ(drb.cn_assoc->sdap_cfg->mapped_qos_flows_to_release.size(), 1);
  EXPECT_EQ(drb.cn_assoc->sdap_cfg->mapped_qos_flows_to_release[0], uint_to_qos_flow_id(3));
  EXPECT_TRUE(rrc_reconfig_args.radio_bearer_cfg->drb_to_release_list.empty());
}
