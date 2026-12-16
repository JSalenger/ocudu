// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/adt/expected.h"
#include "ocudu/fapi/p7/messages/dl_ssb_pdu.h"
#include "ocudu/phy/upper/channel_processors/ssb/ssb_processor.h"
#include <string>

namespace ocudu {
namespace fapi_adaptor {

/// \brief Validates the precoding and beamforming of the given SSB FAPI PDU.
///
/// The SS/PBCH block is transmitted on a single antenna port, so the PDU holds a single wideband BFG with one beam and
/// no PMRG.
///
/// \param[in] fapi_pdu SSB FAPI PDU.
/// \return An error if the precoding and beamforming of the PDU does not follow these rules.
error_type<std::string> validate_ssb_precoding(const fapi::dl_ssb_pdu& fapi_pdu);

/// \brief Helper function that converts from a SSB FAPI PDU to a SSB processor PDU.
///
/// \param[out] proc_pdu SSB processor PDU.
/// \param[in] fapi_pdu FAPI PDU received that contains all the SSB parameters, validated with
///                     \ref validate_ssb_precoding.
/// \param[in] slot Slot when the FAPI PDU was received.
/// \param[in] scs_common Parameter subCarrierSpacingCommon as per TS38.331, Section 6.2.2 \c MIB message.
void convert_ssb_fapi_to_phy(ssb_processor::pdu_t&   proc_pdu,
                             const fapi::dl_ssb_pdu& fapi_pdu,
                             slot_point              slot,
                             subcarrier_spacing      scs_common);

} // namespace fapi_adaptor
} // namespace ocudu
