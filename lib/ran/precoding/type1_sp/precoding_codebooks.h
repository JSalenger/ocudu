// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once
#include "ocudu/ran/antenna_topology.h"
#include "ocudu/ran/precoding/precoding_matrix_indicator.h"
#include "ocudu/ran/precoding_beamforming_composite.h"

namespace ocudu {

/// \brief Calculates the MIMO precoding matrix \f$W_{MIMO}\f$ of a Type I Single-Panel PMI.
///
/// \param[in] pmi        Type I Single-Panel Precoding Matrix Indicator (PMI).
/// \param[in] nof_layers Number of transmission layers, one to four.
/// \return The MIMO precoding matrix described by the PMI.
precoding_weight_matrix calculate_mimo_weights(const pmi_typeI_single_panel& pmi, unsigned nof_layers);

/// \brief Calculates the distinct beams of a Type I Single-Panel PMI in the beam grid of the given antenna topology.
///
/// \param[in] pmi        Type I Single-Panel Precoding Matrix Indicator (PMI).
/// \param[in] nof_layers Number of transmission layers, one to four.
/// \param[in] topology   Antenna topology with a beam grid that realizes the codebook panel \f$(N_1, N_2)\f$.
/// \return The beam identifiers used by the transmission.
precoding_beam_list calculate_beams(const pmi_typeI_single_panel& pmi, unsigned nof_layers, antenna_topology topology);

/// \brief Constructs a precoding weight matrix for a given number of layers for a Type I Single-Panel antenna
/// configuration.
///
/// All weights are derived from TS 38.214 Table 5.2.2.2.1-5 to 5.2.2.2.1-8, which describe CSI reporting using Type I
/// Single-Panel codebook for one to four layers. The generated precoding weights for the first half of ports
/// corresponds to the first polarization, while the second half of ports corresponds to the second polarization.
///
/// \param[in] pmi The Precoding Matrix Indicator (PMI) codebook parameters.
/// \param[in] nof_layers The number of layers used for the transmission.
/// \return A precoding weight matrix for the given number of layers and the given antenna panel distribution.
precoding_weight_matrix make_type1_sp_mode1(const pmi_typeI_single_panel& pmi, unsigned nof_layers);

} // namespace ocudu
