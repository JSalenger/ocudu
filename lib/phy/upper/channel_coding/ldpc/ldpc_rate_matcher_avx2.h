// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief LDPC rate matcher with packed bit interleaving using AVX2.

#pragma once

#include "ldpc_rate_matcher_impl.h"

namespace ocudu {

/// \brief LDPC rate matching implementation, as per TS38.212 Section 5.4.2, that interleaves packed bits with AVX2.
///
/// The interleaver expands blocks of 32 symbols to one bit per byte in registers, concatenates the bits of each symbol
/// and packs the symbols. The remaining symbols are interleaved by the generic implementation. It requires a CPU that
/// supports AVX2.
class ldpc_rate_matcher_avx2 : public ldpc_rate_matcher_impl
{
private:
  // See ldpc_rate_matcher_impl for the documentation.
  void interleave_bits(bit_buffer& out, const bit_buffer& in) const override;
};

} // namespace ocudu
