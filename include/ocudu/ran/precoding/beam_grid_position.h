// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/adt/static_vector.h"
#include "ocudu/ran/antenna_topology.h"
#include "ocudu/ran/precoding/precoding_codebooks.h"

namespace ocudu {

/// Position of a spatial beam in the oversampled beam grid of the panel, as per TS 38.214 Section 5.2.2.2.1.
struct beam_grid_position {
  /// First dimension index, up to \f$N_1 O_1 - 1\f$.
  unsigned dim1;
  /// Second dimension index, up to \f$N_2 O_2 - 1\f$.
  unsigned dim2;
};

/// Distinct spatial beam positions selected by a PMI.
using beam_grid_position_list = static_vector<beam_grid_position, max_nof_beams_per_pmi / 2>;

/// \brief Gets the beams of the given spatial beam positions in the beam grid of the given antenna topology.
///
/// Each spatial beam is allocated to the two polarizations, in the port order of the MIMO precoding matrix.
///
/// \param[in] positions Spatial beam positions.
/// \param[in] n1_n2     Codebook panel configuration \f$(N_1, N_2)\f$ the positions refer to.
/// \param[in] topology  Antenna topology with a beam grid that realizes the codebook panel.
/// \return The beam identifiers, two per position.
/// \remark An assertion is triggered if the topology has no beam grid or its panel differs from the codebook one.
precoding_beam_list get_beams_from_positions(const beam_grid_position_list&   positions,
                                             pmi_codebook_single_panel_config n1_n2,
                                             antenna_topology                 topology);

} // namespace ocudu
