// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/fapi/p7/messages/tx_precoding_and_beamforming_pdu.h"
#include "ocudu/support/ocudu_assert.h"

namespace ocudu {
namespace fapi {

/// \brief Tx precoding and beamforming PDU builder that helps to fill in the parameters specified in SCF-222 v10.0
/// sections 3.4.2.5 and 3.4.2.8.
///
/// It fills a single wideband group.
class tx_precoding_and_beamforming_pdu_builder
{
  tx_precoding_and_beamforming_pdu& pdu;

public:
  explicit tx_precoding_and_beamforming_pdu_builder(tx_precoding_and_beamforming_pdu& pdu_) : pdu(pdu_) {}

  /// \brief Sets the semi-static precoding matrix index of the Tx precoding and beamforming PDU and returns a reference
  /// to the builder.
  ///
  /// These parameters are specified in SCF-222 v10.0 section 3.4.2.5, in table Tx precoding and beamforming PDU.
  /// \remark It replaces any precoding matrix index or precoding weights set before.
  tx_precoding_and_beamforming_pdu_builder& set_pmi(unsigned pm_index)
  {
    get_semi_static_precoding().pmrgs = {static_cast<precoding_matrix_index>(pm_index)};

    return *this;
  }

  /// \brief Sets the semi-static beams of the Tx precoding and beamforming PDU, one per port of the precoding matrix,
  /// and returns a reference to the builder.
  ///
  /// These parameters are specified in SCF-222 v10.0 section 3.4.2.5, in table Tx precoding and beamforming PDU.
  /// \remark It replaces any beams or precoding weights set before.
  tx_precoding_and_beamforming_pdu_builder& set_beams(const precoding_beam_list& beams)
  {
    ocudu_assert(!beams.empty(), "The beam list must not be empty.");
    get_semi_static_precoding().bfgs = {beams};

    return *this;
  }

  /// \brief Sets the dynamic precoding weights of the Tx precoding and beamforming PDU and returns a reference to the
  /// builder.
  ///
  /// These parameters are specified in SCF-222 v10.0 section 3.4.2.8, in table Tx Precoding based on dynamic weight
  /// signalling by L2/L3.
  /// \remark It replaces any precoding and beams set before.
  tx_precoding_and_beamforming_pdu_builder& set_precoding_weights(const precoding_weight_matrix& weights)
  {
    pdu.scheme = tx_precoding_and_beamforming_pdu::dynamic_precoding{.weights = prg_precoding_weights(weights)};

    return *this;
  }

private:
  /// \brief Returns the semi-static precoding of the PDU.
  ///
  /// A PDU that holds no precoding or dynamic precoding weights becomes an empty semi-static one.
  tx_precoding_and_beamforming_pdu::semi_static_precoding& get_semi_static_precoding()
  {
    if (auto* semi_static = std::get_if<tx_precoding_and_beamforming_pdu::semi_static_precoding>(&pdu.scheme)) {
      return *semi_static;
    }

    return pdu.scheme.emplace<tx_precoding_and_beamforming_pdu::semi_static_precoding>();
  }
};

} // namespace fapi
} // namespace ocudu
