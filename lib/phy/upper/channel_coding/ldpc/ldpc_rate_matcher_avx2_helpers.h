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

  // Merge symbol pairs into 20-bit words: (s[2n] << 10) | s[2n + 1].
  __m256i pair_mul = _mm256_set1_epi32((1 << 16) | (1 << 10));
  sym_a            = _mm256_madd_epi16(sym_a, pair_mul);
  sym_b            = _mm256_madd_epi16(sym_b, pair_mul);

  // Merge word pairs into 40-bit words in the 64-bit lanes: (w[2n] << 20) | w[2n + 1].
  sym_a = _mm256_or_si256(_mm256_slli_epi64(sym_a, 20), _mm256_srli_epi64(sym_a, 32));
  sym_b = _mm256_or_si256(_mm256_slli_epi64(sym_b, 20), _mm256_srli_epi64(sym_b, 32));

  // Write the 40-bit words in big-endian order, ten bytes per 128-bit lane.
  __m256i be_shuffle = _mm256_setr_epi8(
      4, 3, 2, 1, 0, 12, 11, 10, 9, 8, -1, -1, -1, -1, -1, -1, 4, 3, 2, 1, 0, 12, 11, 10, 9, 8, -1, -1, -1, -1, -1, -1);
  sym_a = _mm256_shuffle_epi8(sym_a, be_shuffle);
  sym_b = _mm256_shuffle_epi8(sym_b, be_shuffle);

  // Overlapping stores in increasing address order: each one overwrites the padding of the previous one. The last
  // one is split so nothing is written past the 40 bytes.
  _mm_storeu_si128(reinterpret_cast<__m128i*>(out.subspan(0, 16).data()), _mm256_castsi256_si128(sym_a));
  _mm_storeu_si128(reinterpret_cast<__m128i*>(out.subspan(10, 16).data()), _mm256_castsi256_si128(sym_b));
  _mm_storeu_si128(reinterpret_cast<__m128i*>(out.subspan(20, 16).data()), _mm256_extracti128_si256(sym_a, 1));
  __m128i last = _mm256_extracti128_si256(sym_b, 1);
  _mm_storel_epi64(reinterpret_cast<__m128i*>(out.subspan(30, 8).data()), last);
  uint16_t last_two = static_cast<uint16_t>(_mm_extract_epi16(last, 4));
  std::memcpy(out.subspan(38, sizeof(last_two)).data(), &last_two, sizeof(last_two));
}

} // namespace ldpc_rm_avx2
} // namespace ocudu
