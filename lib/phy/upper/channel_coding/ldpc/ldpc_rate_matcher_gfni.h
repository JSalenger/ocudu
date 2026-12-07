// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief LDPC rate matcher with packed bit interleaving using GFNI, AVX2 and BMI2.

#pragma once

#include "ldpc_rate_matcher_impl.h"

namespace ocudu {

/// \brief LDPC rate matching implementation, as per TS38.212 Section 5.4.2, that interleaves packed bits.
///
/// The interleaver uses bit deposit (BMI2) for QPSK and 16-QAM, and GFNI and AVX2 bit matrix transpositions for 64-QAM
/// and higher orders. It requires a CPU that supports GFNI, AVX2 and BMI2.
class ldpc_rate_matcher_gfni : public ldpc_rate_matcher_impl
{
private:
  // See ldpc_rate_matcher_impl for the documentation.
  void interleave_bits(bit_buffer& out, const bit_buffer& in) const override;
};

} // namespace ocudu
