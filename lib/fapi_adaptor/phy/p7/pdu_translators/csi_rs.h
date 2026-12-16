// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/adt/expected.h"
#include "ocudu/fapi/p7/messages/dl_csi_rs_pdu.h"
#include "ocudu/phy/upper/signal_processors/nzp_csi_rs/nzp_csi_rs_generator.h"
#include "ocudu/ran/csi_rs/csi_rs_pattern.h"
#include <string>

namespace ocudu {
namespace fapi_adaptor {

class precoding_matrix_table;

/// \brief Validates the precoding and beamforming of the given NZP-CSI-RS FAPI PDU.
///
/// The CSI-RS ports are never precoded. The PDU either holds no precoding nor beamforming, which maps each CSI-RS port
/// onto the antenna port with the same index, or a single wideband BFG with one beam per CSI-RS port and no PMRG.
///
/// \param[in] fapi_pdu NZP-CSI-RS FAPI PDU.
/// \return An error if the precoding and beamforming of the PDU does not follow these rules.
error_type<std::string> validate_csi_rs_precoding(const fapi::dl_csi_rs_pdu& fapi_pdu);

/// \brief Helper function that converts from a CSI-RS FAPI PDU to a NZP-CSI-RS processor PDU.
///
/// \param[out] proc_pdu NZP-CSI-RS processor PDU.
/// \param[in] fapi_pdu FAPI PDU received that contains all the CSI-RS parameters.
/// \param[in] slot Slot when the FAPI PDU was received.
/// \param[in] cell_bandwidth_prb Cell bandwidth in PRB.
void convert_csi_rs_fapi_to_phy(nzp_csi_rs_generator::config_t& proc_pdu,
                                const fapi::dl_csi_rs_pdu&      fapi_pdu,
                                slot_point                      slot,
                                uint16_t                        cell_bandwidth_prb,
                                const precoding_matrix_table&   pm_table);

/// \brief Gets the CSI-RS pattern from the given FAPI PDU.
///
/// \param[out] pattern CSI-RS pattern.
/// \param[in] fapi_pdu FAPI PDU received that contains all the CSI-RS parameters.
/// \param[in] cell_bandwidth_prb Cell bandwidth in PRB.
void get_csi_rs_pattern_from_fapi_pdu(csi_rs_pattern&            pattern,
                                      const fapi::dl_csi_rs_pdu& fapi_pdu,
                                      uint16_t                   cell_bandwidth_prb);

} // namespace fapi_adaptor
} // namespace ocudu
