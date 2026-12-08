// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "ocudu/ran/precoding/precoding_codebooks.h"
#include "two_port/precoding_codebooks.h"
#include "type1_sp/precoding_codebooks.h"
#include "type2/precoding_codebooks.h"
#include "ocudu/adt/format.h"
#include "ocudu/adt/interval.h"
#include "ocudu/ran/beamforming/beam_identifier_helpers.h"
#include "ocudu/ran/precoding/beam_grid_position.h"
#include "ocudu/ran/precoding/precoding_codebook_properties.h"

using namespace ocudu;

precoding_weight_matrix ocudu::make_single_port()
{
  return make_one_layer_one_port(1, 0);
}

precoding_weight_matrix ocudu::make_one_layer_one_port(unsigned nof_ports, unsigned selected_i_port)
{
  interval<unsigned, false> selected_i_port_range(0, nof_ports);
  ocudu_assert(selected_i_port_range.contains(selected_i_port),
               "The given port identifier (i.e., {}) is out of the valid range {}",
               selected_i_port,
               selected_i_port_range);

  precoding_weight_matrix result(1, nof_ports);

  // Set weights per port.
  for (unsigned i_port = 0; i_port != nof_ports; ++i_port) {
    cf_t port_weight = (i_port == selected_i_port) ? 1.0F : 0.0F;
    result.set_coefficient(port_weight, 0, i_port);
  }

  return result;
}

precoding_weight_matrix ocudu::make_one_layer_all_ports(unsigned nof_ports)
{
  interval<unsigned, true> nof_ports_range(1, precoding_constants::MAX_NOF_PORTS);
  ocudu_assert(nof_ports_range.contains(nof_ports),
               "The number of ports (i.e., {}) is out of the valid range {}.",
               nof_ports,
               nof_ports_range);

  precoding_weight_matrix result(1, nof_ports);

  // Set normalized weights per port.
  cf_t weight = {1.0F / std::sqrt(static_cast<float>(nof_ports)), 0.0F};
  for (unsigned i_port = 0; i_port != nof_ports; ++i_port) {
    result.set_coefficient(weight, 0, i_port);
  }

  return result;
}

precoding_weight_matrix ocudu::make_identity(unsigned nof_streams)
{
  static constexpr interval<unsigned, true> nof_streams_range(1, precoding_constants::MAX_NOF_LAYERS);

  ocudu_assert(nof_streams_range.contains(nof_streams),
               "The number of streams (i.e., {}) is out of the valid range {}.",
               nof_streams,
               nof_streams_range);

  precoding_weight_matrix result(nof_streams, nof_streams);

  cf_t normalised_weight = 1.0F / std::sqrt(static_cast<float>(nof_streams));

  // Set weights per port.
  for (unsigned i_layer = 0; i_layer != nof_streams; ++i_layer) {
    for (unsigned i_port = 0; i_port != nof_streams; ++i_port) {
      cf_t weight = (i_layer == i_port) ? normalised_weight : 0.0F;
      result.set_coefficient(weight, i_layer, i_port);
    }
  }
  return result;
}

antenna_topology ocudu::get_single_panel_topology(pmi_codebook_single_panel_config n1_n2)
{
  switch (n1_n2) {
    case pmi_codebook_single_panel_config::two_one:
      return antenna_topology::single_panel_two_one;
    case pmi_codebook_single_panel_config::four_one:
      return antenna_topology::single_panel_four_one;
    case pmi_codebook_single_panel_config::two_two:
      return antenna_topology::single_panel_two_two;
    default:
      break;
  }
  report_error("No supported antenna topology realizes the single-panel configuration {}.",
               static_cast<unsigned>(n1_n2));
}

pmi_codebook_single_panel_config ocudu::get_single_panel_config(antenna_topology topology, unsigned nof_ports)
{
  if (has_beam_grid(topology)) {
    report_error_if_not(get_total_nof_ports(topology) == nof_ports,
                        "The antenna topology {} has {} ports, but the cell has {}.",
                        to_string(topology),
                        get_total_nof_ports(topology),
                        nof_ports);

    switch (topology) {
      case antenna_topology::single_panel_two_one:
        return pmi_codebook_single_panel_config::two_one;
      case antenna_topology::single_panel_two_two:
        return pmi_codebook_single_panel_config::two_two;
      case antenna_topology::single_panel_four_one:
        return pmi_codebook_single_panel_config::four_one;
      default:
        report_error("The antenna topology {} has no single-panel codebook configuration.", to_string(topology));
    }
  }

  switch (nof_ports) {
    case 4:
      return pmi_codebook_single_panel_config::two_one;
    case 8:
      return pmi_codebook_single_panel_config::four_one;
    default:
      break;
  }
  report_error("No single-panel codebook configuration is defined for the antenna topology {} with {} ports.",
               to_string(topology),
               nof_ports);
}

precoding_beam_list ocudu::get_beams_from_positions(const beam_grid_position_list&   positions,
                                                    pmi_codebook_single_panel_config n1_n2,
                                                    antenna_topology                 topology)
{
  const pmi_codebook_single_panel_info& info = get_single_panel_info(n1_n2);
  ocudu_assert(has_beam_grid(topology) && (get_nof_antenna_elements_dim1(topology) == info.n1) &&
                   (get_nof_antenna_elements_dim2(topology) == info.n2),
               "The antenna topology {} does not realize the codebook panel N1={} N2={}.",
               to_string(topology),
               info.n1,
               info.n2);

  // Each spatial beam is allocated to the two polarizations.
  precoding_beam_list beams;
  for (const beam_grid_position& position : positions) {
    beams.push_back(get_beam_id(topology, 0, 0, position.dim1, position.dim2));
    beams.push_back(get_beam_id(topology, 0, 1, position.dim1, position.dim2));
  }

  return beams;
}

namespace {

/// MIMO precoding matrix and beam list calculator from a given Precoding Matrix Indicator (PMI).
struct mimo_matrix_calculator {
  /// Number of transmission layers.
  unsigned nof_layers;

  precoding_beamforming_composite operator()(std::monostate) const
  {
    ocudu_assertion_failure("Unsupported PMI codebook configuration");
    return {};
  }

  precoding_beamforming_composite operator()(const pmi_two_antenna_port&) const
  {
    ocudu_assertion_failure("Unsupported PMI codebook configuration");
    return {};
  }

  precoding_beamforming_composite operator()(const pmi_typeI_single_panel& pmi) const
  {
    return {calculate_mimo_weights(pmi, nof_layers),
            calculate_beams(pmi, nof_layers, get_single_panel_topology(pmi.panel_config.n1_n2))};
  }

  precoding_beamforming_composite operator()(const pmi_typeII& pmi) const
  {
    return {calculate_mimo_weights(pmi, nof_layers),
            calculate_beams(pmi, nof_layers, get_single_panel_topology(pmi.config.n1_n2))};
  }
};

/// MIMO precoding matrix \f$W_{MIMO}\f$ calculator from a given PMI.
struct mimo_weights_calculator {
  /// Number of transmission layers.
  unsigned nof_layers;

  precoding_weight_matrix operator()(std::monostate) const
  {
    ocudu_assertion_failure("Unsupported PMI codebook configuration");
    return {};
  }

  precoding_weight_matrix operator()(const pmi_two_antenna_port&) const
  {
    ocudu_assertion_failure("Unsupported PMI codebook configuration");
    return {};
  }

  precoding_weight_matrix operator()(const pmi_typeI_single_panel& pmi) const
  {
    return calculate_mimo_weights(pmi, nof_layers);
  }

  precoding_weight_matrix operator()(const pmi_typeII& pmi) const { return calculate_mimo_weights(pmi, nof_layers); }
};

/// Beam list calculator from a given PMI.
struct beams_calculator {
  /// Number of transmission layers.
  unsigned nof_layers;
  /// Antenna topology with a beam grid.
  antenna_topology topology;

  precoding_beam_list operator()(std::monostate) const
  {
    ocudu_assertion_failure("Unsupported PMI codebook configuration");
    return {};
  }

  precoding_beam_list operator()(const pmi_two_antenna_port&) const
  {
    ocudu_assertion_failure("Unsupported PMI codebook configuration");
    return {};
  }

  precoding_beam_list operator()(const pmi_typeI_single_panel& pmi) const
  {
    return calculate_beams(pmi, nof_layers, topology);
  }

  precoding_beam_list operator()(const pmi_typeII& pmi) const { return calculate_beams(pmi, nof_layers, topology); }
};

/// Precoding weight matrix calculator from a given PMI.
struct precoding_calculator {
  /// Number of transmission layers.
  unsigned nof_layers;

  precoding_weight_matrix operator()(std::monostate) const
  {
    ocudu_assertion_failure("Unsupported PMI codebook configuration");
    return {};
  }

  precoding_weight_matrix operator()(const pmi_two_antenna_port& pmi) const
  {
    switch (nof_layers) {
      case 1:
        return make_one_layer_two_ports(pmi.pmi);
      case 2:
        return make_two_layer_two_ports(pmi.pmi);
      default:
        ocudu_assertion_failure("Unsupported PMI codebook configuration");
    }
    return {};
  }

  precoding_weight_matrix operator()(const pmi_typeI_single_panel& pmi) const
  {
    return make_type1_sp_mode1(pmi, nof_layers);
  }

  precoding_weight_matrix operator()(const pmi_typeII& pmi) const { return make_type2(pmi, nof_layers); }
};

} // namespace

precoding_beamforming_composite ocudu::get_mimo_matrix_from_pmi(const precoding_matrix_indicator& pmi,
                                                                unsigned                          nof_layers)
{
  return std::visit(mimo_matrix_calculator{nof_layers}, pmi);
}

precoding_weight_matrix ocudu::get_mimo_weights_from_pmi(const precoding_matrix_indicator& pmi, unsigned nof_layers)
{
  return std::visit(mimo_weights_calculator{nof_layers}, pmi);
}

precoding_beam_list
ocudu::get_beams_from_pmi(const precoding_matrix_indicator& pmi, unsigned nof_layers, antenna_topology topology)
{
  return std::visit(beams_calculator{nof_layers, topology}, pmi);
}

precoding_weight_matrix ocudu::make_precoding(const precoding_matrix_indicator& pmi, unsigned nof_layers)
{
  return std::visit(precoding_calculator{nof_layers}, pmi);
}
