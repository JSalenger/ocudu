// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/adt/expected.h"
#include "ocudu/fapi/p7/messages/tx_precoding_and_beamforming_pdu.h"
#include "ocudu/fapi_adaptor/precoding_matrix_table.h"
#include "ocudu/ran/beamforming/beam_identifier_helpers.h"
#include "ocudu/ran/precoding_beamforming_configuration.h"
#include <fmt/format.h>
#include <string>

namespace ocudu {
namespace fapi_adaptor {

/// \brief Validates the precoding of the given transmission precoding and beamforming PDU.
///
/// \return An error if the PDU carries neither precoding nor beams, selects an entry the precoding matrix table does
/// not hold, or carries a number of beams different from the ports of the selected entry.
inline error_type<std::string> validate_precoding(const fapi::tx_precoding_and_beamforming_pdu& pdu,
                                                  const precoding_matrix_table&                 pm_table)
{
  const fapi::tx_precoding_and_beamforming_pdu::prgs_info& prg = pdu.prg;

  if (std::holds_alternative<std::monostate>(prg.precoding) && prg.beams.empty()) {
    return make_unexpected(std::string("The PRG has neither precoding nor beams."));
  }

  const auto* index = std::get_if<fapi::precoding_matrix_index>(&prg.precoding);
  if (index == nullptr) {
    return {};
  }

  if (!pm_table.contains(*index)) {
    return make_unexpected(fmt::format("Invalid precoding matrix index {}, table size {}.", *index, pm_table.size()));
  }

  unsigned nof_ports = pm_table.get_entry(*index).get_nof_ports();
  if (!prg.beams.empty() && (prg.beams.size() != nof_ports)) {
    return make_unexpected(fmt::format(
        "The PRG carries {} beams, but precoding matrix index {} has {} ports.", prg.beams.size(), *index, nof_ports));
  }

  return {};
}

/// \brief Returns the precoding configuration of the given transmission precoding and beamforming PDU.
///
/// The PDU holds either no precoding, the index of an entry of the precoding matrix table, or the precoding weights:
/// - no precoding: the beams carry the layers, one beam per layer;
/// - table index: the entry gives the MIMO precoding matrix and the beams carry its ports; an empty beam list
///   selects the antenna ports; and
/// - precoding weights: they give the precoding matrix over the antenna ports.
inline precoding_beamforming_configuration get_precoding_config(const fapi::tx_precoding_and_beamforming_pdu& pdu,
                                                                const precoding_matrix_table&                 pm_table)
{
  const fapi::tx_precoding_and_beamforming_pdu::prgs_info& prg = pdu.prg;

  if (std::holds_alternative<std::monostate>(prg.precoding)) {
    ocudu_assert(!prg.beams.empty(), "The PRG has neither precoding nor beams.");
    return precoding_beamforming_configuration::make_wideband(prg.beams);
  }

  if (const auto* index = std::get_if<fapi::precoding_matrix_index>(&prg.precoding)) {
    precoding_weight_matrix weights = to_precoding_weight_matrix(pm_table.get_entry(*index));
    if (prg.beams.empty()) {
      return precoding_beamforming_configuration::make_wideband(weights);
    }

    ocudu_assert(prg.beams.size() == weights.get_nof_ports(),
                 "The PRG carries {} beams, but precoding matrix index {} has {} ports.",
                 prg.beams.size(),
                 *index,
                 weights.get_nof_ports());
    return precoding_beamforming_configuration::make_wideband(weights, prg.beams);
  }

  return precoding_beamforming_configuration::make_wideband(
      precoding_weight_matrix{std::get<fapi::prg_precoding_weights>(prg.precoding)});
}

} // namespace fapi_adaptor
} // namespace ocudu
