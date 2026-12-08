// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief AVX2 helpers of the LDPC rate matchers.

#pragma once

#include "ocudu/adt/span.h"
#include "ocudu/support/ocudu_assert.h"
#include <cstdint>
#include <cstring>
#include <immintrin.h>

namespace ocudu {
namespace ldpc_rm_avx2 {

/// \brief Packs 32 symbols of ten bits into 40 bytes, most significant bit first.
///
/// It is shared by the 1024-QAM interleavers of the AVX2 and the GFNI rate matchers (see ldpc_rate_matcher_avx2 and
/// ldpc_rate_matcher_gfni). It uses AVX2 instructions only.
///
/// \param[out] out Destination of the 40 bytes.
/// \param[in]  hi  Two most significant bits of each symbol, one symbol per byte.
/// \param[in]  lo  Eight least significant bits of each symbol, one symbol per byte.
__always_inline void pack_qm10_x32(span<uint8_t> out, __m256i hi, __m256i lo)
{
  ocudu_assert(out.size() == 40, "The output has {} bytes instead of 40.", out.size());

  // 16-bit symbols. Low half: symbols 0-7 and 16-23. High half: symbols 8-15 and 24-31.
  __m256i sym_a = _mm256_unpacklo_epi8(lo, hi);
  __m256i sym_b = _mm256_unpackhi_epi8(lo, hi);

  // Every four symbols span five bytes. Shift symbol k of each group of four left by 6 - 2k, so that its high byte
  // holds the bits of byte k of the group and its low byte the bits of byte k + 1.
  __m256i group_shift = _mm256_setr_epi16(64, 16, 4, 1, 64, 16, 4, 1, 64, 16, 4, 1, 64, 16, 4, 1);
  sym_a               = _mm256_mullo_epi16(sym_a, group_shift);
  sym_b               = _mm256_mullo_epi16(sym_b, group_shift);

  // Merge the high and the low bytes into ten bytes per 128-bit lane. The high lane also places its last four bytes
  // at the end, for the last store.
  // clang-format off
  __m256i high_bytes = _mm256_setr_epi8(1, 3, 5, 7, -1, 9, 11, 13, 15, -1, -1, -1, -1, -1, -1, -1,
                                        1, 3, 5, 7, -1, 9, 11, 13, 15, -1, -1, -1, 11, 13, 15, -1);
  __m256i low_bytes  = _mm256_setr_epi8(-1, 0, 2, 4, 6, -1, 8, 10, 12, 14, -1, -1, -1, -1, -1, -1,
                                        -1, 0, 2, 4, 6, -1, 8, 10, 12, 14, -1, -1, 8, 10, 12, 14);
  // clang-format on
  sym_a = _mm256_or_si256(_mm256_shuffle_epi8(sym_a, high_bytes), _mm256_shuffle_epi8(sym_a, low_bytes));
  sym_b = _mm256_or_si256(_mm256_shuffle_epi8(sym_b, high_bytes), _mm256_shuffle_epi8(sym_b, low_bytes));

  // Overlapping stores in increasing address order: each one overwrites the padding of the previous one. The last
  // one is split so nothing is written past the 40 bytes.
  _mm_storeu_si128(reinterpret_cast<__m128i*>(out.subspan(0, 16).data()), _mm256_castsi256_si128(sym_a));
  _mm_storeu_si128(reinterpret_cast<__m128i*>(out.subspan(10, 16).data()), _mm256_castsi256_si128(sym_b));
  _mm_storeu_si128(reinterpret_cast<__m128i*>(out.subspan(20, 16).data()), _mm256_extracti128_si256(sym_a, 1));
  __m128i last = _mm256_extracti128_si256(sym_b, 1);
  _mm_storel_epi64(reinterpret_cast<__m128i*>(out.subspan(30, 8).data()), last);
  uint32_t last_four = static_cast<uint32_t>(_mm_extract_epi32(last, 3));
  std::memcpy(out.subspan(36, sizeof(last_four)).data(), &last_four, sizeof(last_four));
}

} // namespace ldpc_rm_avx2
} // namespace ocudu
