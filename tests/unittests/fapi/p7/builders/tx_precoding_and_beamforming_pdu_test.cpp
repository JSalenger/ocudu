// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "ocudu/fapi/p7/builders/tx_precoding_and_beamforming_pdu_builder.h"
#include <gtest/gtest.h>

using namespace ocudu;
using namespace fapi;

using semi_static_precoding = tx_precoding_and_beamforming_pdu::semi_static_precoding;
using dynamic_precoding     = tx_precoding_and_beamforming_pdu::dynamic_precoding;

TEST(tx_precoding_and_beamforming_pdu_builder_test, precoding_is_unset_until_a_builder_method_sets_it)
{
  tx_precoding_and_beamforming_pdu pdu;

  EXPECT_TRUE(std::holds_alternative<std::monostate>(pdu.scheme));
}

TEST(tx_precoding_and_beamforming_pdu_builder_test, set_pmi_stores_the_precoding_matrix_index)
{
  static constexpr unsigned pm_index = 4;

  tx_precoding_and_beamforming_pdu         pdu;
  tx_precoding_and_beamforming_pdu_builder builder(pdu);

  builder.set_pmi(pm_index);

  const auto* semi_static = std::get_if<semi_static_precoding>(&pdu.scheme);
  ASSERT_NE(semi_static, nullptr);
  ASSERT_EQ(1, semi_static->pmrgs.size());
  EXPECT_EQ(pm_index, semi_static->pmrgs.front());
  EXPECT_TRUE(semi_static->bfgs.empty());
}

TEST(tx_precoding_and_beamforming_pdu_builder_test, set_pmi_zero_is_told_apart_from_an_unset_precoding)
{
  tx_precoding_and_beamforming_pdu         pdu;
  tx_precoding_and_beamforming_pdu_builder builder(pdu);

  builder.set_pmi(0);

  const auto* semi_static = std::get_if<semi_static_precoding>(&pdu.scheme);
  ASSERT_NE(semi_static, nullptr);
  ASSERT_EQ(1, semi_static->pmrgs.size());
  EXPECT_EQ(0, semi_static->pmrgs.front());
}

TEST(tx_precoding_and_beamforming_pdu_builder_test, set_precoding_weights_copies_every_weight)
{
  static constexpr unsigned nof_layers = 2;
  static constexpr unsigned nof_ports  = 4;

  precoding_weight_matrix weights(
      {{1, 0}, {0, 1}, {-1, 0}, {0, -1}, {0.5, 0.5}, {-0.5, 0.5}, {0.5, -0.5}, {-0.5, -0.5}}, nof_layers, nof_ports);
  tx_precoding_and_beamforming_pdu         pdu;
  tx_precoding_and_beamforming_pdu_builder builder(pdu);

  builder.set_precoding_weights(weights);

  const auto* dynamic = std::get_if<dynamic_precoding>(&pdu.scheme);
  ASSERT_NE(dynamic, nullptr);
  EXPECT_EQ(0, dynamic->prg_size);
  ASSERT_EQ(nof_layers, dynamic->weights.get_nof_layers());
  ASSERT_EQ(nof_ports, dynamic->weights.get_nof_ports());
  for (unsigned i_layer = 0; i_layer != nof_layers; ++i_layer) {
    for (unsigned i_port = 0; i_port != nof_ports; ++i_port) {
      EXPECT_EQ(weights.get_coefficient(i_layer, i_port), dynamic->weights.get_coefficient(i_layer, i_port))
          << "layer=" << i_layer << " port=" << i_port;
    }
  }
}

TEST(tx_precoding_and_beamforming_pdu_builder_test, set_beams_stores_one_beam_per_virtual_port)
{
  precoding_beam_list                      beams = {to_beam_id(6), to_beam_id(2)};
  tx_precoding_and_beamforming_pdu         pdu;
  tx_precoding_and_beamforming_pdu_builder builder(pdu);

  builder.set_beams(beams);

  const auto* semi_static = std::get_if<semi_static_precoding>(&pdu.scheme);
  ASSERT_NE(semi_static, nullptr);
  ASSERT_EQ(1, semi_static->bfgs.size());
  EXPECT_EQ(beams, semi_static->bfgs.front());
  EXPECT_TRUE(semi_static->pmrgs.empty());
}

TEST(tx_precoding_and_beamforming_pdu_builder_test, set_pmi_and_beams_stores_both)
{
  static constexpr unsigned pm_index = 7;

  precoding_beam_list                      beams = {to_beam_id(8), to_beam_id(9)};
  tx_precoding_and_beamforming_pdu         pdu;
  tx_precoding_and_beamforming_pdu_builder builder(pdu);

  builder.set_pmi(pm_index).set_beams(beams);

  const auto* semi_static = std::get_if<semi_static_precoding>(&pdu.scheme);
  ASSERT_NE(semi_static, nullptr);
  ASSERT_EQ(1, semi_static->pmrgs.size());
  EXPECT_EQ(pm_index, semi_static->pmrgs.front());
  ASSERT_EQ(1, semi_static->bfgs.size());
  EXPECT_EQ(beams, semi_static->bfgs.front());
}

TEST(tx_precoding_and_beamforming_pdu_builder_test, setting_a_precoding_replaces_the_previous_one)
{
  static constexpr unsigned nof_layers = 1;
  static constexpr unsigned nof_ports  = 2;
  static constexpr unsigned pm_index   = 3;

  precoding_weight_matrix                  weights({{1, 0}, {0, 1}}, nof_layers, nof_ports);
  precoding_beam_list                      beams = {to_beam_id(4), to_beam_id(5)};
  tx_precoding_and_beamforming_pdu         pdu;
  tx_precoding_and_beamforming_pdu_builder builder(pdu);

  builder.set_pmi(0).set_beams({to_beam_id(1), to_beam_id(2)}).set_precoding_weights(weights);
  EXPECT_TRUE(std::holds_alternative<dynamic_precoding>(pdu.scheme));

  builder.set_pmi(1).set_pmi(pm_index).set_beams(beams);
  const auto* semi_static = std::get_if<semi_static_precoding>(&pdu.scheme);
  ASSERT_NE(semi_static, nullptr);
  ASSERT_EQ(1, semi_static->pmrgs.size());
  EXPECT_EQ(pm_index, semi_static->pmrgs.front());
  ASSERT_EQ(1, semi_static->bfgs.size());
  EXPECT_EQ(beams, semi_static->bfgs.front());
}
