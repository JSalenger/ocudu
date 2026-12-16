// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/adt/expected.h"
#include "ocudu/fapi/p7/messages/tx_precoding_and_beamforming_pdu.h"
#include "ocudu/fapi_adaptor/precoding_matrix_table.h"
#include "ocudu/ran/beamforming/beam_identifier_helpers.h"
#include "ocudu/ran/precoding/precoding_codebooks.h"
#include "ocudu/ran/precoding_beamforming_configuration.h"
#include <fmt/format.h>
#include <string>

namespace ocudu {
namespace fapi_adaptor {

/// \brief Validates that the given transmission precoding and beamforming PDU only uses wideband groups.
///
/// [Implementation-defined] A single wideband group is supported, so every group size must be zero.
inline error_type<std::string> validate_wideband_groups(const fapi::tx_precoding_and_beamforming_pdu& pdu)
{
  if (const auto* semi_static =
          std::get_if<fapi::tx_precoding_and_beamforming_pdu::semi_static_precoding>(&pdu.scheme)) {
    if (semi_static->bfg_size != 0 || semi_static->pmrg_size != 0) {
      return make_unexpected(fmt::format("Only wideband groups are supported, but bfg_size={} and pmrg_size={}.",
                                         semi_static->bfg_size,
                                         semi_static->pmrg_size));
    }
    return {};
  }

  if (const auto* dynamic = std::get_if<fapi::tx_precoding_and_beamforming_pdu::dynamic_precoding>(&pdu.scheme)) {
    if (dynamic->prg_size != 0) {
      return make_unexpected(fmt::format("Only a wideband PRG is supported, but prg_size={}.", dynamic->prg_size));
    }
  }

  return {};
}

/// \brief Validates the precoding of the given transmission precoding and beamforming PDU.
///
/// \param[in] pdu      Transmission precoding and beamforming PDU.
/// \param[in] pm_table Precoding matrix table.
///
/// \return An error describing the first rule the PDU violates:
/// - a group size is not zero, see \ref validate_wideband_groups;
/// - a semi-static precoding carries neither PMRG nor BFG;
/// - a BFG carries no beams;
/// - the precoding matrix index selects no entry of the precoding matrix table;
/// - the BFG carries a number of beams different from the ports of the selected entry.
inline error_type<std::string> validate_precoding(const fapi::tx_precoding_and_beamforming_pdu& pdu,
                                                  const precoding_matrix_table&                 pm_table)
{
  if (error_type<std::string> groups = validate_wideband_groups(pdu); !groups.has_value()) {
    return groups;
  }

  const auto* semi_static = std::get_if<fapi::tx_precoding_and_beamforming_pdu::semi_static_precoding>(&pdu.scheme);
  // Neither the identity precoding nor the dynamic weights carry anything else to validate.
  if (semi_static == nullptr) {
    return {};
  }

  // A semi-static precoding carries a PMRG, a BFG or both; without either, the PDU holds std::monostate.
  if (semi_static->pmrgs.empty() && semi_static->bfgs.empty()) {
    return make_unexpected(std::string("The semi-static precoding has neither PMRG nor BFG."));
  }

  // A BFG carries at least one beam.
  if (!semi_static->bfgs.empty() && semi_static->bfgs.front().empty()) {
    return make_unexpected(std::string("The BFG has no beams."));
  }

  // Beams only: nothing left to check.
  if (semi_static->pmrgs.empty()) {
    return {};
  }

  // The precoding matrix index selects an entry of the table.
  fapi::precoding_matrix_index index = semi_static->pmrgs.front();
  if (!pm_table.contains(index)) {
    return make_unexpected(fmt::format("Invalid precoding matrix index {}, table size {}.", index, pm_table.size()));
  }

  // The BFG carries one beam per port of the precoding matrix.
  unsigned nof_ports = pm_table.get_entry(index).get_nof_ports();
  if (!semi_static->bfgs.empty() && (semi_static->bfgs.front().size() != nof_ports)) {
    return make_unexpected(fmt::format("The BFG carries {} beams, but precoding matrix index {} has {} ports.",
                                       semi_static->bfgs.front().size(),
                                       index,
                                       nof_ports));
  }

  return {};
}

/// \brief Returns the precoding configuration of the given transmission precoding and beamforming PDU.
///
/// The PDU holds either no precoding nor beamforming, dynamic precoding weights, or semi-static precoding with a
/// precoding matrix, beams or both:
/// - neither precoding nor beamforming: each layer is mapped onto the antenna port with the same index;
/// - precoding weights: they give the precoding matrix over the antenna ports;
/// - beams only: the beams carry the layers, one beam per layer;
/// - precoding matrix only: the entry gives the precoding matrix over the antenna ports;
/// - precoding matrix and beams: the entry gives the MIMO precoding matrix and the beams carry its ports.
///
/// \param[in] pdu        Transmission precoding and beamforming PDU, validated with \ref validate_precoding.
/// \param[in] pm_table   Precoding matrix table.
/// \param[in] nof_layers Number of layers of the transmission, or number of ports of a CSI-RS.
inline precoding_beamforming_configuration get_precoding_config(const fapi::tx_precoding_and_beamforming_pdu& pdu,
                                                                const precoding_matrix_table&                 pm_table,
                                                                unsigned nof_layers)
{
  if (const auto* dynamic = std::get_if<fapi::tx_precoding_and_beamforming_pdu::dynamic_precoding>(&pdu.scheme)) {
    return precoding_beamforming_configuration::make_wideband(precoding_weight_matrix{dynamic->weights});
  }

  if (std::holds_alternative<std::monostate>(pdu.scheme)) {
    return precoding_beamforming_configuration::make_wideband(make_identity(nof_layers));
  }

  const auto& semi_static = std::get<fapi::tx_precoding_and_beamforming_pdu::semi_static_precoding>(pdu.scheme);
  if (semi_static.pmrgs.empty()) {
    return precoding_beamforming_configuration::make_wideband(semi_static.bfgs.front());
  }

  fapi::precoding_matrix_index index   = semi_static.pmrgs.front();
  precoding_weight_matrix      weights = to_precoding_weight_matrix(pm_table.get_entry(index));
  if (semi_static.bfgs.empty()) {
    return precoding_beamforming_configuration::make_wideband(weights);
  }

  const precoding_beam_list& beams = semi_static.bfgs.front();
  ocudu_assert(beams.size() == weights.get_nof_ports(),
               "The BFG carries {} beams, but precoding matrix index {} has {} ports.",
               beams.size(),
               index,
               weights.get_nof_ports());
  return precoding_beamforming_configuration::make_wideband(weights, beams);
}

} // namespace fapi_adaptor
} // namespace ocudu
