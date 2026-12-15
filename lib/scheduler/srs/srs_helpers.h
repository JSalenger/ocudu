// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "../cell/resource_grid.h"
#include "ocudu/ran/srs/srs_configuration.h"
#include "ocudu/scheduler/result/srs_info.h"

namespace ocudu {

/// Builds the SRS PDU of an SRS resource.
srs_info make_srs_pdu(rnti_t rnti, const bwp_configuration& ul_bwp_cfg, const srs_config::srs_resource& srs_res);

/// Returns the symbols and the CRBs that an SRS resource occupies in the UL resource grid.
grant_info get_srs_grant(const bwp_configuration& ul_bwp_cfg, const srs_config::srs_resource& srs_res);

} // namespace ocudu
