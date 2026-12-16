// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "precoding.h"
#include "ocudu/fapi/p7/builders/tx_precoding_and_beamforming_pdu_builder.h"
#include "ocudu/fapi_adaptor/digital_beam_table.h"
#include "ocudu/fapi_adaptor/precoding_codebook_generator.h"
#include "ocudu/ran/beamforming/beam_identifier_helpers.h"
#include "ocudu/ran/beamforming/beam_weights_codebook.h"
#include "ocudu/ran/beamforming/beam_weights_codebook_generator.h"
#include "ocudu/ran/csi_report/csi_report_formatters.h"
#include "ocudu/ran/precoding/precoding_codebook_configuration.h"
#include "ocudu/ran/precoding/precoding_codebook_type1_helpers.h"
#include "ocudu/ran/precoding/precoding_codebooks.h"
#include "ocudu/ran/precoding/precoding_weight_matrix_formatters.h"
#include "fmt/ostream.h"
#include "fmt/std.h"
#include <gtest/gtest.h>

using namespace ocudu;
using namespace fapi_adaptor;

namespace ocudu {

std::ostream& operator<<(std::ostream& os, const precoding_weight_matrix& matrix)
{
  fmt::print(os, "{}", matrix);
  return os;
}

} // namespace ocudu

/// Tolerance of the floating-point comparisons of the factorization.
static constexpr float tolerance = 1e-5;

namespace {

/// Precoding mapper of the MAC side and precoding matrix table of the PHY side, built from the same configuration.
struct precoding_tools {
  std::unique_ptr<precoding_codebook_mapper>    mapper;
  std::unique_ptr<const precoding_matrix_table> pm_table;
};

} // namespace

/// Builds the precoding tools of the given codebook and antenna topology.
static precoding_tools make_tools(const pmi_codebook_config& codebook, antenna_topology topology)
{
  return {generate_precoding_mapper(0, codebook, topology), generate_pm_table(codebook, topology)};
}

/// Returns every Type I single-panel PMI of the codebook for the given number of layers.
static std::vector<pmi_typeI_single_panel> get_all_pmis(const pmi_codebook_typeI_single_panel& codebook_config,
                                                        unsigned                               nof_layers)
{
  pmi_typeI_single_panel_param_ranges param_ranges = get_pmi_ranges_typeI_single_panel(codebook_config, nof_layers);

  std::vector<pmi_typeI_single_panel> pmis;
  for (uint8_t i_1_1 = 0; i_1_1 != param_ranges.i_1_1; ++i_1_1) {
    for (uint8_t i_1_2 = 0; i_1_2 != std::max(param_ranges.i_1_2, 1U); ++i_1_2) {
      for (uint8_t i_1_3 = 0; i_1_3 != std::max(param_ranges.i_1_3, 1U); ++i_1_3) {
        for (uint8_t i_2 = 0; i_2 != param_ranges.i_2; ++i_2) {
          pmis.push_back({.panel_config = codebook_config,
                          .i_1_1        = i_1_1,
                          .i_1_2        = (param_ranges.i_1_2 > 0) ? std::optional(i_1_2) : std::nullopt,
                          .i_1_3        = (param_ranges.i_1_3 > 0) ? std::optional(i_1_3) : std::nullopt,
                          .i_2          = i_2});
        }
      }
    }
  }
  return pmis;
}

/// \brief Returns the precoding configuration that the PHY-side adaptor builds for the given mapping.
///
/// It builds the FAPI PDU that the MAC-side adaptor sends and resolves it as the PHY-side adaptor does.
static precoding_beamforming_configuration resolve(const precoding_matrix_mapping& mapping,
                                                   const precoding_matrix_table&   pm_table)
{
  fapi::tx_precoding_and_beamforming_pdu         pdu;
  fapi::tx_precoding_and_beamforming_pdu_builder builder(pdu);
  builder.set_pmi(mapping.pm_index);
  if (!mapping.beams.empty()) {
    builder.set_beams(mapping.beams);
  }
  return get_precoding_config(pdu, pm_table, pm_table.get_entry(mapping.pm_index).get_nof_layers());
}

/// Returns the precoding configuration built from the given precoding matrix over the antenna ports.
static precoding_beamforming_configuration make_antenna_port_config(const precoding_weight_matrix& matrix)
{
  return precoding_beamforming_configuration::make_wideband(matrix, get_default_beam_list(matrix.get_nof_ports()));
}

/// Checks that the table entry holds the given matrix, contiguous per layer.
static void check_layer_contiguous_entry(const precoding_matrix_table_entry& entry,
                                         const precoding_weight_matrix&      matrix)
{
  ASSERT_EQ(entry.get_nof_layers(), matrix.get_nof_layers());
  ASSERT_EQ(entry.get_nof_ports(), matrix.get_nof_ports());
  span<const cf_t> weights = entry.get_weights();
  ASSERT_EQ(weights.size(), matrix.get_nof_layers() * matrix.get_nof_ports());
  for (unsigned i_layer = 0, nof_layers = entry.get_nof_layers(); i_layer != nof_layers; ++i_layer) {
    span<const cf_t> layer_weights = entry.get_layer_weights(i_layer);
    ASSERT_EQ(layer_weights.size(), matrix.get_nof_ports());
    ASSERT_EQ(layer_weights.data(), weights.data() + i_layer * entry.get_nof_ports());
    for (unsigned i_port = 0, nof_ports = entry.get_nof_ports(); i_port != nof_ports; ++i_port) {
      ASSERT_EQ(layer_weights[i_port], matrix.get_coefficient(i_layer, i_port))
          << fmt::format("layer={} port={}", i_layer, i_port);
    }
  }
}

/// \brief Checks the indices that select the antenna ports with a fixed matrix.
///
/// The SSB, PDCCH, PRS and omnidirectional PDSCH entries hold one layer on the first port, the CSI-RS entry the
/// identity. None of them carries beams.
static void check_fixed_entries(const precoding_tools& tools, unsigned nof_ports)
{
  const precoding_codebook_mapper& mapper   = *tools.mapper;
  const precoding_matrix_table&    pm_table = *tools.pm_table;

  const precoding_weight_matrix one_layer_one_port = make_one_layer_one_port(nof_ports, 0);
  for (unsigned pm_index : {mapper.map(mac_ssb_precoding_info{}),
                            mapper.map(mac_pdcch_precoding_info{}),
                            mapper.map(mac_prs_precoding_info{}),
                            mapper.map(mac_pdsch_precoding_info{}, 1).pm_index}) {
    ASSERT_TRUE(pm_table.contains(pm_index));
    ASSERT_TRUE(mapper.map(pm_index).beams.empty());
    ASSERT_EQ(resolve(mapper.map(pm_index), pm_table), make_antenna_port_config(one_layer_one_port))
        << fmt::format("pm_index={}", pm_index);
  }

  unsigned csi_rs_index = mapper.map(mac_csi_rs_precoding_info{});
  ASSERT_TRUE(pm_table.contains(csi_rs_index));
  ASSERT_TRUE(mapper.map(csi_rs_index).beams.empty());
  ASSERT_EQ(resolve(mapper.map(csi_rs_index), pm_table), make_antenna_port_config(make_identity(nof_ports)));
}

/// \brief Checks that both mapper entry points agree on every index of the table.
///
/// Every index of the table maps onto itself, and an index beyond the table maps onto no beams.
static void check_mapper_entry_points(const precoding_tools& tools)
{
  unsigned table_size = tools.pm_table->size();
  ASSERT_GT(table_size, 0U);
  for (unsigned pm_index = 0; pm_index != table_size; ++pm_index) {
    ASSERT_TRUE(tools.pm_table->contains(pm_index)) << fmt::format("pm_index={}", pm_index);
    ASSERT_EQ(tools.mapper->map(pm_index).pm_index, pm_index);
  }
  precoding_matrix_mapping beyond = tools.mapper->map(table_size);
  ASSERT_EQ(beyond.pm_index, table_size);
  ASSERT_TRUE(beyond.beams.empty());
}

/// Checks that the PDSCH mapping of the MAC precoding information matches the mapping of its index.
static void check_same_mapping(const precoding_matrix_mapping& mapping, const precoding_codebook_mapper& mapper)
{
  precoding_matrix_mapping by_index = mapper.map(mapping.pm_index);
  ASSERT_EQ(by_index.pm_index, mapping.pm_index);
  ASSERT_EQ(by_index.beams, mapping.beams);
}

TEST(precoding_codebook_generator, one_port)
{
  precoding_tools tools = make_tools(pmi_codebook_one_port{}, antenna_topology::one_port);

  precoding_matrix_mapping mapping = tools.mapper->map(mac_pdsch_precoding_info{.report = std::monostate{}}, 1);
  check_same_mapping(mapping, *tools.mapper);
  ASSERT_TRUE(mapping.beams.empty());
  check_layer_contiguous_entry(tools.pm_table->get_entry(mapping.pm_index), make_single_port());
  ASSERT_EQ(resolve(mapping, *tools.pm_table), make_antenna_port_config(make_single_port()));

  check_fixed_entries(tools, 1);
  check_mapper_entry_points(tools);
}

TEST(precoding_codebook_generator, two_port)
{
  precoding_tools tools = make_tools(pmi_codebook_two_port{}, antenna_topology::two_port);

  for (unsigned nof_layers = 1; nof_layers != 3; ++nof_layers) {
    for (uint8_t pmi = 0, nof_pmis = 4 >> (nof_layers - 1); pmi != nof_pmis; ++pmi) {
      mac_pdsch_precoding_info info;
      info.report.emplace(precoding_matrix_indicator{pmi_two_antenna_port{pmi}});

      precoding_matrix_mapping mapping = tools.mapper->map(info, nof_layers);
      check_same_mapping(mapping, *tools.mapper);
      ASSERT_TRUE(mapping.beams.empty());

      precoding_weight_matrix expected = make_precoding(pmi_two_antenna_port{pmi}, nof_layers);
      check_layer_contiguous_entry(tools.pm_table->get_entry(mapping.pm_index), expected);
      ASSERT_EQ(resolve(mapping, *tools.pm_table), make_antenna_port_config(expected))
          << fmt::format("nof_layers={} pmi={}", nof_layers, pmi);
    }
  }

  check_fixed_entries(tools, 2);
  check_mapper_entry_points(tools);
}

class typeI_single_panel_fixture : public ::testing::TestWithParam<pmi_codebook_typeI_single_panel>
{};

// Without a beam grid, the table holds the complete precoding over the antenna ports for every rank, and no index
// carries beams.
TEST_P(typeI_single_panel_fixture, holds_complete_precoding_without_beams)
{
  const pmi_codebook_typeI_single_panel& codebook_config = GetParam();

  unsigned         nof_ports = get_precoding_codebook_antenna_ports(codebook_config);
  antenna_topology topology  = get_single_panel_antenna_topology(nof_ports).value();
  ASSERT_FALSE(has_beam_grid(topology));

  precoding_tools tools = make_tools(codebook_config, topology);

  for (unsigned nof_layers = 1; nof_layers <= nof_ports; ++nof_layers) {
    for (const pmi_typeI_single_panel& pmi : get_all_pmis(codebook_config, nof_layers)) {
      mac_pdsch_precoding_info info;
      info.report.emplace(pmi);

      precoding_matrix_mapping mapping = tools.mapper->map(info, nof_layers);
      check_same_mapping(mapping, *tools.mapper);
      ASSERT_TRUE(mapping.beams.empty());

      precoding_weight_matrix expected = make_precoding(pmi, nof_layers);
      check_layer_contiguous_entry(tools.pm_table->get_entry(mapping.pm_index), expected);
      ASSERT_EQ(resolve(mapping, *tools.pm_table), make_antenna_port_config(expected))
          << fmt::format("nof_layers={} pmi={}", nof_layers, precoding_matrix_indicator{pmi});
    }
  }

  check_fixed_entries(tools, nof_ports);
  check_mapper_entry_points(tools);
}

INSTANTIATE_TEST_SUITE_P(SinglePanelConfigs,
                         typeI_single_panel_fixture,
                         ::testing::Values(pmi_codebook_typeI_single_panel{pmi_codebook_single_panel_config::two_one,
                                                                           pmi_codebook_typeI_mode::one},
                                           pmi_codebook_typeI_single_panel{pmi_codebook_single_panel_config::two_two,
                                                                           pmi_codebook_typeI_mode::one},
                                           pmi_codebook_typeI_single_panel{pmi_codebook_single_panel_config::four_one,
                                                                           pmi_codebook_typeI_mode::one}));

class beam_grid_topology_fixture : public ::testing::TestWithParam<antenna_topology>
{};

// With a beam grid, the table holds the MIMO matrix of the PMI and the mapper the beams. The PHY side resolves them
// into the MIMO matrix + spatial beams composite, and the beams times the matrix give the complete precoding.
TEST_P(beam_grid_topology_fixture, holds_mimo_matrix_and_beams)
{
  antenna_topology topology  = GetParam();
  unsigned         nof_ports = get_total_nof_ports(topology);

  pmi_codebook_config codebook = get_pmi_codebook_config(topology, nof_ports);
  const auto*         typeI_sp = std::get_if<pmi_codebook_typeI_single_panel>(&codebook);
  ASSERT_NE(typeI_sp, nullptr);
  ASSERT_EQ(get_single_panel_topology(typeI_sp->n1_n2), topology);

  precoding_tools          tools = make_tools(codebook, topology);
  const digital_beam_table dbt(generate_beam_weights_codebook(topology));

  // Only the identity (index 0) and the CSI-RS matrices exceed the layers of the beam grid split.
  unsigned csi_rs_index = tools.mapper->map(mac_csi_rs_precoding_info{});
  for (unsigned pm_index = 1, table_size = tools.pm_table->size(); pm_index != table_size; ++pm_index) {
    if (pm_index != csi_rs_index) {
      ASSERT_LE(tools.pm_table->get_entry(pm_index).get_nof_layers(), max_nof_typeI_sp_two_beam_layers)
          << fmt::format("pm_index={}", pm_index);
    }
  }

  unsigned max_nof_layers = std::min(nof_ports, max_nof_typeI_sp_two_beam_layers);
  for (unsigned nof_layers = 1; nof_layers <= max_nof_layers; ++nof_layers) {
    for (const pmi_typeI_single_panel& pmi : get_all_pmis(*typeI_sp, nof_layers)) {
      std::string context = fmt::format("nof_layers={} pmi={}", nof_layers, precoding_matrix_indicator{pmi});

      mac_pdsch_precoding_info info;
      info.report.emplace(pmi);

      precoding_matrix_mapping mapping = tools.mapper->map(info, nof_layers);
      check_same_mapping(mapping, *tools.mapper);

      // Same composite as the PMI MIMO matrix and beams.
      precoding_beamforming_composite expected = {get_mimo_weights_from_pmi(pmi, nof_layers),
                                                  get_beams_from_pmi(pmi, nof_layers, topology)};
      ASSERT_EQ(mapping.beams, expected.beams) << context;
      precoding_matrix_table_entry entry = tools.pm_table->get_entry(mapping.pm_index);
      check_layer_contiguous_entry(entry, expected.mimo);
      ASSERT_EQ(resolve(mapping, *tools.pm_table), precoding_beamforming_configuration::make_wideband(expected))
          << context;

      // DB times PM gives the complete precoding of the PMI.
      precoding_weight_matrix reference = make_precoding(pmi, nof_layers);
      for (unsigned i_layer = 0; i_layer != nof_layers; ++i_layer) {
        span<const cf_t> layer_weights = entry.get_layer_weights(i_layer);
        for (unsigned i_antenna = 0; i_antenna != nof_ports; ++i_antenna) {
          cf_t coefficient = 0;
          for (unsigned i_port = 0, nof_beams = mapping.beams.size(); i_port != nof_beams; ++i_port) {
            coefficient += dbt.get_weights(mapping.beams[i_port])[i_antenna] * layer_weights[i_port];
          }
          cf_t expected_coefficient = reference.get_coefficient(i_layer, i_antenna);
          ASSERT_NEAR(coefficient.real(), expected_coefficient.real(), tolerance) << context;
          ASSERT_NEAR(coefficient.imag(), expected_coefficient.imag(), tolerance) << context;
        }
      }
    }
  }

  check_fixed_entries(tools, nof_ports);
  check_mapper_entry_points(tools);
}

INSTANTIATE_TEST_SUITE_P(BeamGridTopologies,
                         beam_grid_topology_fixture,
                         ::testing::Values(antenna_topology::single_panel_two_one,
                                           antenna_topology::single_panel_two_two,
                                           antenna_topology::single_panel_four_one),
                         [](const ::testing::TestParamInfo<antenna_topology>& param_info) {
                           return std::string(to_string(param_info.param));
                         });

class digital_beam_table_fixture : public ::testing::TestWithParam<antenna_topology>
{};

// The table holds the codebook weights of every beam, contiguous per beam.
TEST_P(digital_beam_table_fixture, matches_beam_weights_codebook)
{
  antenna_topology            topology = GetParam();
  const beam_weights_codebook codebook = generate_beam_weights_codebook(topology);
  const digital_beam_table    dbt(codebook);

  ASSERT_EQ(dbt.get_nof_beams(), codebook.get_nof_beams());
  ASSERT_EQ(dbt.get_nof_antennas(), codebook.get_nof_antennas());
  ASSERT_EQ(dbt.get_nof_antennas(), get_total_nof_ports(topology));
  ASSERT_EQ(dbt.get_nof_beams(), get_total_nof_beams(topology));
  for (unsigned i_beam = 0, nof_beams = dbt.get_nof_beams(); i_beam != nof_beams; ++i_beam) {
    span<const cf_t> weights = dbt.get_weights(to_beam_id(i_beam));
    ASSERT_EQ(weights.size(), dbt.get_nof_antennas());
    for (unsigned i_antenna = 0, nof_antennas = dbt.get_nof_antennas(); i_antenna != nof_antennas; ++i_antenna) {
      ASSERT_EQ(weights[i_antenna], codebook.get_coefficient(to_beam_id(i_beam), i_antenna))
          << fmt::format("beam={} antenna={}", i_beam, i_antenna);
    }
  }
}

INSTANTIATE_TEST_SUITE_P(AllTopologies,
                         digital_beam_table_fixture,
                         ::testing::ValuesIn(all_antenna_topologies),
                         [](const ::testing::TestParamInfo<antenna_topology>& param_info) {
                           return std::string(to_string(param_info.param));
                         });
