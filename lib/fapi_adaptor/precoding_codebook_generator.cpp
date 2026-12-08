// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "ocudu/fapi_adaptor/precoding_codebook_generator.h"
#include "precoding_codebook_mapper_functions.h"
#include "ocudu/fapi_adaptor/precoding_codebook_mapper.h"
#include "ocudu/ran/antenna_topology.h"
#include "ocudu/ran/precoding/precoding_codebook_properties.h"
#include "ocudu/ran/precoding/precoding_codebook_type1_helpers.h"
#include "ocudu/ran/precoding/precoding_codebooks.h"

using namespace ocudu;
using namespace fapi_adaptor;

/// \brief Returns the maximum number of PDSCH layers that the Type I single-panel codebook generates.
///
/// Without a beam grid, every rank of the codebook is generated. With a beam grid, the ranks are limited to those whose
/// PMIs select at most two beams, as the split into \f$W_{MIMO}\f$ and a beam list supports no more.
static unsigned get_max_nof_pdsch_layers(const pmi_codebook_typeI_single_panel& codebook_config,
                                         antenna_topology                       topology)
{
  unsigned max_rank = get_precoding_codebook_max_rank(codebook_config);
  if (has_beam_grid(topology)) {
    return std::min(max_rank, max_nof_typeI_sp_two_beam_layers);
  }
  return max_rank;
}

/// Generates SSB codebooks and precoding matrices for the given number of ports.
template <typename Builder>
static unsigned generate_ssb(unsigned offset, unsigned nof_ports, Builder& builder)
{
  precoding_weight_matrix precoding = make_one_layer_one_port(nof_ports, 0);
  unsigned                pm_index  = offset + get_ssb_precoding_matrix_index();
  builder.add_matrix(pm_index, precoding);

  return ++offset;
}

/// Generates PDCCH codebooks and precoding matrices for the given number of ports.
template <typename Builder>
static unsigned generate_pdcch(unsigned offset, unsigned nof_ports, Builder& builder)
{
  precoding_weight_matrix precoding = make_one_layer_one_port(nof_ports, 0);
  unsigned                pm_index  = offset + get_pdcch_precoding_matrix_index();
  builder.add_matrix(pm_index, precoding);

  return ++offset;
}

/// Generates DL-PRS codebooks and precoding matrices for the given number of ports.
template <typename Builder>
static unsigned generate_prs(unsigned offset, unsigned nof_ports, Builder& builder)
{
  precoding_weight_matrix precoding = make_one_layer_one_port(nof_ports, 0);
  unsigned                pm_index  = offset + get_prs_precoding_matrix_index();
  builder.add_matrix(pm_index, precoding);

  return ++offset;
}

/// Generates CSI-RS codebooks and precoding matrices for the given number of ports.
template <typename Builder>
static unsigned generate_csi_rs(unsigned offset, unsigned nof_ports, Builder& builder)
{
  precoding_weight_matrix precoding = make_identity(nof_ports);
  unsigned                pm_index  = offset + get_csi_rs_precoding_matrix_index();
  builder.add_matrix(pm_index, precoding);

  return ++offset;
}

/// Generates PDSCH omnidirectional codebook and precoding matrices for the given number of ports.
template <typename Builder>
static unsigned generate_pdsch_omnidirectional(unsigned offset, unsigned nof_ports, Builder& builder)
{
  precoding_weight_matrix precoding = make_one_layer_one_port(nof_ports, 0);
  unsigned                pm_index  = offset + get_pdsch_omnidirectional_precoding_matrix_index();
  builder.add_matrix(pm_index, precoding);

  return ++offset;
}

/// Generates one-port PDSCH codebooks and precoding matrices.
template <typename Builder>
static unsigned generate_pdsch_one_port(unsigned offset, Builder& builder)
{
  precoding_weight_matrix precoding = make_single_port();
  unsigned                pm_index  = offset + get_pdsch_one_port_precoding_matrix_index();
  builder.add_matrix(pm_index, precoding);

  return ++offset;
}

/// Generates the identity matrix.
template <typename Builder>
static unsigned generate_identity_matrix(unsigned offset, Builder& builder, unsigned nof_layers)
{
  precoding_weight_matrix precoding = make_identity(nof_layers);
  builder.add_matrix(0, precoding);

  return ++offset;
}

/// Generates two-port PDSCH codebooks and precoding matrices for one layer.
template <typename Builder>
static unsigned generate_pdsch_2_ports_1_layer(unsigned offset, Builder& builder)
{
  unsigned base_offset = offset;
  for (unsigned i = 0, e = 4; i != e; ++i) {
    unsigned pm_index = base_offset + get_pdsch_two_port_precoding_matrix_index(i);
    builder.add_pmi(pm_index, pmi_two_antenna_port{.pmi = static_cast<uint8_t>(i)}, 1);
    offset = pm_index;
  }
  return ++offset;
}

/// Generates two-port PDSCH codebooks and precoding matrices for two layers.
template <typename Builder>
static unsigned generate_pdsch_2_ports_2_layers(unsigned offset, Builder& builder)
{
  unsigned base_offset = offset;
  for (unsigned i = 0, e = 2; i != e; ++i) {
    unsigned pm_index = base_offset + get_pdsch_two_port_precoding_matrix_index(i);
    builder.add_pmi(pm_index, pmi_two_antenna_port{.pmi = static_cast<uint8_t>(i)}, 2);
    offset = pm_index;
  }

  return ++offset;
}

/// Generates PDSCH single-panel type 1 precoding matrices codebook for a number of layers.
template <typename Builder>
static unsigned generate_pdsch_sp_type1(unsigned                              offset,
                                        const pmi_codebook_typeI_single_panel panel,
                                        unsigned                              nof_layers,
                                        Builder&                              builder)
{
  unsigned base_offset = offset;

  // Get parameter ranges.
  pmi_typeI_single_panel_param_ranges param_ranges = get_pmi_ranges_typeI_single_panel(panel, nof_layers);

  unsigned nof_i_1_1 = param_ranges.i_1_1;
  unsigned nof_i_1_2 = param_ranges.i_1_2;
  unsigned nof_i_1_3 = param_ranges.i_1_3;
  unsigned nof_i_2   = param_ranges.i_2;

  for (uint8_t i_1_1 = 0; i_1_1 != nof_i_1_1; ++i_1_1) {
    for (uint8_t i_1_2 = 0; i_1_2 != nof_i_1_2; ++i_1_2) {
      for (uint8_t i_1_3 = 0; i_1_3 != nof_i_1_3; ++i_1_3) {
        for (uint8_t i_2 = 0; i_2 != nof_i_2; ++i_2) {
          pmi_typeI_single_panel pmi = {.panel_config = panel,
                                        .i_1_1        = i_1_1,
                                        .i_1_2        = (param_ranges.i_1_2 > 0) ? std::optional(i_1_2) : std::nullopt,
                                        .i_1_3        = (param_ranges.i_1_3 > 0) ? std::optional(i_1_3) : std::nullopt,
                                        .i_2          = i_2};

          unsigned pm_index = base_offset + get_pdsch_single_panel_type1_precoding_matrix_index(param_ranges, pmi);
          builder.add_pmi(pm_index, pmi, nof_layers);

          offset = pm_index;
        }
      }
    }
  }

  return ++offset;
}

namespace {

/// Dispatches the codebook entry enumeration to the correct handler for the PMI codebook type.
template <typename Builder>
struct codebook_entries_enumerator {
  precoding_codebook_mapper_codebook_offset_configuration& mapper_offsets;
  Builder&                                                 builder;
  antenna_topology                                         topology;

  void operator()(std::monostate) const { ocudu_assertion_failure("Unsupported PMI codebook configuration"); }

  void operator()(const pmi_codebook_one_port&) const
  {
    unsigned                  offset    = 0U;
    static constexpr unsigned nof_ports = 1U;

    offset = generate_identity_matrix(offset, builder, nof_ports);
    mapper_offsets.ssb_codebook_offsets.push_back(offset);
    offset                           = generate_ssb(offset, nof_ports, builder);
    mapper_offsets.pdsch_omni_offset = offset;
    offset                           = generate_pdsch_omnidirectional(offset, nof_ports, builder);
    mapper_offsets.pdsch_codebook_offsets.push_back(offset);
    offset = generate_pdsch_one_port(offset, builder);
    mapper_offsets.pdcch_codebook_offsets.push_back(offset);
    offset = generate_pdcch(offset, nof_ports, builder);
    mapper_offsets.csi_rs_codebook_offsets.push_back(offset);
    offset = generate_csi_rs(offset, nof_ports, builder);
    mapper_offsets.prs_codebook_offsets.push_back(offset);
    generate_prs(offset, nof_ports, builder);
  }

  void operator()(const pmi_codebook_two_port&) const
  {
    unsigned                  offset    = 0U;
    static constexpr unsigned nof_ports = 2U;

    offset = generate_identity_matrix(offset, builder, nof_ports);
    mapper_offsets.ssb_codebook_offsets.push_back(offset);
    offset = generate_ssb(offset, nof_ports, builder);
    mapper_offsets.pdcch_codebook_offsets.push_back(offset);
    offset                           = generate_pdcch(offset, nof_ports, builder);
    mapper_offsets.pdsch_omni_offset = offset;
    offset                           = generate_pdsch_omnidirectional(offset, nof_ports, builder);
    mapper_offsets.pdsch_codebook_offsets.push_back(offset);
    offset = generate_pdsch_2_ports_1_layer(offset, builder);
    mapper_offsets.pdsch_codebook_offsets.push_back(offset);
    offset = generate_pdsch_2_ports_2_layers(offset, builder);
    mapper_offsets.csi_rs_codebook_offsets.push_back(offset);
    offset = generate_csi_rs(offset, nof_ports, builder);
    mapper_offsets.prs_codebook_offsets.push_back(offset);
    generate_prs(offset, nof_ports, builder);
  }

  void operator()(const pmi_codebook_typeI_single_panel& codebook_config) const
  {
    unsigned nof_ports = get_precoding_codebook_antenna_ports(codebook_config);
    unsigned offset    = 0U;

    offset = generate_identity_matrix(offset, builder, nof_ports);
    mapper_offsets.ssb_codebook_offsets.push_back(offset);
    offset = generate_ssb(offset, nof_ports, builder);
    mapper_offsets.pdcch_codebook_offsets.push_back(offset);
    offset                           = generate_pdcch(offset, nof_ports, builder);
    mapper_offsets.pdsch_omni_offset = offset;
    offset                           = generate_pdsch_omnidirectional(offset, nof_ports, builder);
    for (unsigned nof_layers = 1, max_nof_layers = get_max_nof_pdsch_layers(codebook_config, topology);
         nof_layers <= max_nof_layers;
         ++nof_layers) {
      mapper_offsets.pdsch_codebook_offsets.push_back(offset);
      offset = generate_pdsch_sp_type1(offset, codebook_config, nof_layers, builder);
    }
    mapper_offsets.csi_rs_codebook_offsets.push_back(offset);
    offset = generate_csi_rs(offset, nof_ports, builder);
    mapper_offsets.prs_codebook_offsets.push_back(offset);
    generate_prs(offset, nof_ports, builder);
  }

  void operator()(const pmi_codebook_typeII&) const
  {
    report_fatal_error("Static generation and mapping of Type II precoding matrices is not supported.");
  }
};

/// Builds the precoding matrix table from the precoding matrix of every enumerated index.
struct pm_table_builder {
  precoding_matrix_table& table;
  antenna_topology        topology;

  void add_matrix(unsigned pm_index, const precoding_weight_matrix& matrix) const { table.add(pm_index, matrix); }

  /// \brief Adds the precoding matrix of the given PMI.
  ///
  /// The precoding of a PMI is \f$W_{PMI} = W_{BF} \cdot W_{MIMO}\f$, as per TS38.214 Section 5.2.2.2. A topology with
  /// a beam grid keeps \f$W_{MIMO}\f$, the beams carry \f$W_{BF}\f$. A topology with no beam grid cannot steer a beam,
  /// so it keeps the complete \f$W_{PMI}\f$ over the antenna ports.
  void add_pmi(unsigned pm_index, const precoding_matrix_indicator& pmi, unsigned nof_layers) const
  {
    if (has_beam_grid(topology) && std::holds_alternative<pmi_typeI_single_panel>(pmi)) {
      table.add(pm_index, get_mimo_weights_from_pmi(pmi, nof_layers));
      return;
    }
    table.add(pm_index, make_precoding(pmi, nof_layers));
  }
};

/// Builds the beam list of every enumerated index for the mapper.
struct mapper_beams_builder {
  std::vector<precoding_beam_list>& beams;
  antenna_topology                  topology;

  /// The matrices that select the antenna ports carry no beams.
  void add_matrix(unsigned pm_index, const precoding_weight_matrix& /* matrix */) const { reserve_index(pm_index); }

  /// Only the Type I single-panel PMIs on a topology with a beam grid carry beams.
  void add_pmi(unsigned pm_index, const precoding_matrix_indicator& pmi, unsigned nof_layers) const
  {
    reserve_index(pm_index);
    if (has_beam_grid(topology) && std::holds_alternative<pmi_typeI_single_panel>(pmi)) {
      beams[pm_index] = get_beams_from_pmi(pmi, nof_layers, topology);
    }
  }

private:
  void reserve_index(unsigned pm_index) const
  {
    if (pm_index >= beams.size()) {
      beams.resize(pm_index + 1);
    }
  }
};

} // namespace

/// \brief Iterates over the precoding matrix indices of the codebook in a deterministic order.
///
/// The PHY side and the MAC side iterate over the same indices, so the precoding matrix table and the mapper always
/// agree.
template <typename Builder>
static precoding_codebook_mapper_codebook_offset_configuration
iterate_codebook_entries(Builder& builder, const pmi_codebook_config& codebook_config, antenna_topology topology)
{
  unsigned nof_ports = get_precoding_codebook_antenna_ports(codebook_config);

  report_fatal_error_if_not(get_total_nof_ports(topology) == nof_ports,
                            "The antenna topology has {} ports, but the codebook has {}.",
                            get_total_nof_ports(topology),
                            nof_ports);

  precoding_codebook_mapper_codebook_offset_configuration mapper_offsets;
  std::visit(codebook_entries_enumerator<Builder>{mapper_offsets, builder, topology}, codebook_config);

  return mapper_offsets;
}

pmi_codebook_config ocudu::fapi_adaptor::get_pmi_codebook_config(antenna_topology topology, unsigned nof_ports)
{
  switch (nof_ports) {
    case 1:
      return pmi_codebook_one_port{};
    case 2:
      return pmi_codebook_two_port{};
    default:
      return pmi_codebook_typeI_single_panel{
          .n1_n2 = get_single_panel_config(topology, nof_ports),
          .mode  = pmi_codebook_typeI_mode::one,
      };
  }
}

std::unique_ptr<const precoding_matrix_table>
ocudu::fapi_adaptor::generate_pm_table(const pmi_codebook_config& codebook_config, antenna_topology topology)
{
  auto             table = std::make_unique<precoding_matrix_table>();
  pm_table_builder builder{*table, topology};
  iterate_codebook_entries(builder, codebook_config, topology);

  return table;
}

std::unique_ptr<precoding_codebook_mapper>
ocudu::fapi_adaptor::generate_precoding_mapper(unsigned                   sector_id,
                                               const pmi_codebook_config& codebook_config,
                                               antenna_topology           topology)
{
  std::vector<precoding_beam_list>                        beams;
  mapper_beams_builder                                    builder{beams, topology};
  precoding_codebook_mapper_codebook_offset_configuration mapper_offsets =
      iterate_codebook_entries(builder, codebook_config, topology);

  return std::make_unique<precoding_codebook_mapper>(sector_id, mapper_offsets, std::move(beams));
}
