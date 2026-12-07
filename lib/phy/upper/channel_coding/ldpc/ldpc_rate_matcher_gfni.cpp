// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "ldpc_rate_matcher_gfni.h"
#include "ldpc_rate_matcher_avx2_helpers.h"
#include "ocudu/ocuduvec/copy.h"
#include "ocudu/support/math/endianess_convert.h"
#include "ocudu/support/ocudu_assert.h"
#include <array>
#include <cstring>
#include <immintrin.h>

using namespace ocudu;

/// \brief Reads 64 bits from an MSB-first packed buffer starting at bit \c pos.
///
/// The bit at \c pos goes to the most significant bit of the result. Only the 57 most significant bits are valid if
/// \c pos is not a multiple of eight. The eight bytes starting at byte <tt>pos / 8</tt> must be within \c data.
static uint64_t load_bits_msb(span<const uint8_t> data, unsigned pos)
{
  return read_u64_be(data.subspan(pos / 8, sizeof(uint64_t))) << (pos % 8);
}

/// \brief Returns the bit deposit masks of a 64-bit word that holds 64 / Qm symbols of Qm bits, most significant bit
/// first.
///
/// The mask of row \c j selects bit \c j of every symbol, counted from the most significant bit of the symbol.
template <unsigned Qm>
static constexpr std::array<uint64_t, Qm> deposit_masks()
{
  std::array<uint64_t, Qm> masks = {};
  for (unsigned j = 0; j != Qm; ++j) {
    for (unsigned s = 0; s != 64 / Qm; ++s) {
      masks[j] |= uint64_t(1) << (63 - s * Qm - j);
    }
  }
  return masks;
}

/// \brief Carries out bit interleaving on packed bits with bit deposit, for two and four bits per symbol.
///
/// Each 64-bit output word holds 64 / Qm symbols. Each row contributes 64 / Qm consecutive bits, which a bit deposit
/// spreads with a period of Qm bits. The remainder symbols are interleaved one by one.
template <unsigned Qm>
static void interleave_bits_packed_pdep(bit_buffer& out, const bit_buffer& in)
{
  static_assert((Qm == 2) || (Qm == 4), "Bit deposit interleaving supports two and four bits per symbol.");
  static constexpr unsigned nof_symbols_word = 64 / Qm;
  static constexpr auto     masks            = deposit_masks<Qm>();

  unsigned            K         = out.size() / Qm;
  span<const uint8_t> in_bytes  = in.get_buffer();
  span<uint8_t>       out_bytes = out.get_buffer();

  unsigned i = 0;
  for (unsigned i_end = (K / nof_symbols_word) * nof_symbols_word; i != i_end; i += nof_symbols_word) {
    uint64_t word = 0;
    for (unsigned j = 0; j != Qm; ++j) {
      uint64_t row = load_bits_msb(in_bytes, j * K + i) >> (64 - nof_symbols_word);
      word |= _pdep_u64(row, masks[j]);
    }
    write_u64_be(out_bytes.subspan(i * Qm / 8, sizeof(word)), word);
  }

  for (; i != K; ++i) {
    unsigned symbol = 0;
    for (unsigned j = 0; j != Qm; ++j) {
      symbol = (symbol << 1) | in.extract(j * K + i, 1);
    }
    out.insert(symbol, i * Qm, Qm);
  }
}

/// Number of symbols of a block of the transposition-based packed interleaver.
static constexpr unsigned gfni_block_nof_symbols = 256;

/// \brief Reads 256 bits from an MSB-first packed buffer starting at bit \c pos.
/// \remark The 33 bytes starting at byte <tt>pos / 8</tt> must be within \c data.
static __m256i load_bits_x256(span<const uint8_t> data, unsigned pos)
{
  data           = data.subspan(pos / 8, 33);
  unsigned shift = pos % 8;
  __m256i  first = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(data.first(32).data()));
  __m256i  next  = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(data.last(32).data()));
  // Byte-wise funnel shift: (first << shift) | (next >> (8 - shift)). The 16-bit shifts leak bits across bytes, which
  // the masks clear.
  __m256i head = _mm256_and_si256(_mm256_sll_epi16(first, _mm_cvtsi32_si128(shift)),
                                  _mm256_set1_epi8(static_cast<char>(0xff << shift)));
  __m256i tail = _mm256_and_si256(_mm256_srl_epi16(next, _mm_cvtsi32_si128(8 - shift)),
                                  _mm256_set1_epi8(static_cast<char>(0xff >> (8 - shift))));
  return _mm256_or_si256(head, tail);
}

/// \brief Transposes eight rows of 256 bits into 256 bytes.
///
/// Bit \c k of row \c r becomes bit <tt>7 - r</tt> of byte \c k, so that row zero is the most significant bit.
///
/// \param[out] v    Bytes 32 * n to 32 * n + 31 in v[n].
/// \param[in]  r    Rows, most significant bit first.
static void transpose_8x256(__m256i* v, const __m256i* r)
{
  // Gather the bytes of the eight rows with the same index in a 64-bit word: c[m] holds the words of the bytes 2m and
  // 2m + 1 of each 128-bit lane.
  __m256i a0 = _mm256_unpacklo_epi8(r[0], r[1]);
  __m256i a1 = _mm256_unpackhi_epi8(r[0], r[1]);
  __m256i a2 = _mm256_unpacklo_epi8(r[2], r[3]);
  __m256i a3 = _mm256_unpackhi_epi8(r[2], r[3]);
  __m256i a4 = _mm256_unpacklo_epi8(r[4], r[5]);
  __m256i a5 = _mm256_unpackhi_epi8(r[4], r[5]);
  __m256i a6 = _mm256_unpacklo_epi8(r[6], r[7]);
  __m256i a7 = _mm256_unpackhi_epi8(r[6], r[7]);

  __m256i b0 = _mm256_unpacklo_epi16(a0, a2);
  __m256i b1 = _mm256_unpackhi_epi16(a0, a2);
  __m256i b2 = _mm256_unpacklo_epi16(a1, a3);
  __m256i b3 = _mm256_unpackhi_epi16(a1, a3);
  __m256i b4 = _mm256_unpacklo_epi16(a4, a6);
  __m256i b5 = _mm256_unpackhi_epi16(a4, a6);
  __m256i b6 = _mm256_unpacklo_epi16(a5, a7);
  __m256i b7 = _mm256_unpackhi_epi16(a5, a7);

  __m256i c[8] = {_mm256_unpacklo_epi32(b0, b4),
                  _mm256_unpackhi_epi32(b0, b4),
                  _mm256_unpacklo_epi32(b1, b5),
                  _mm256_unpackhi_epi32(b1, b5),
                  _mm256_unpacklo_epi32(b2, b6),
                  _mm256_unpackhi_epi32(b2, b6),
                  _mm256_unpacklo_epi32(b3, b7),
                  _mm256_unpackhi_epi32(b3, b7)};

  // Each 64-bit word is an 8x8 bit matrix with one row per byte. The affine transform of the byte 0x80 >> k with that
  // matrix gives bit k of every row, with row r in bit 7 - r.
  const __m256i unit = _mm256_set1_epi64x(0x0102040810204080);
  for (__m256i& word : c) {
    word = _mm256_gf2p8affine_epi64_epi8(unit, word, 0);
  }

  // Restore the byte order across the 128-bit lanes.
  for (unsigned k = 0; k != 4; ++k) {
    v[k]     = _mm256_permute2x128_si256(c[2 * k], c[2 * k + 1], 0x20);
    v[4 + k] = _mm256_permute2x128_si256(c[2 * k], c[2 * k + 1], 0x31);
  }
}

/// \brief Transposes and packs a block of 256 symbols, as per TS38.212 Section 5.4.2.2.
///
/// \param[out] out Destination of the <tt>32 * Qm</tt> bytes of the interleaved symbols.
/// \param[in]  in  Selected bits, most significant bit first, with padding.
/// \param[in]  K   Number of symbols. Bit \c j of symbol \c i is the bit <tt>j * K + i</tt> of \c in.
/// \param[in]  i   Index of the first symbol of the block.
/// \remark Only the modulation orders that use GFNI are specialized.
template <unsigned Qm>
static void gfni_block(span<uint8_t> out, span<const uint8_t> in, unsigned K, unsigned i);

/// Transposes and packs a block of 256 symbols of 6 bits starting at symbol \c i into 192 bytes.
template <>
void gfni_block<6>(span<uint8_t> out, span<const uint8_t> in, unsigned K, unsigned i)
{
  // Pairs of 6-bit symbols into 12 bits, and pairs of 12-bit words into 24 bits.
  const __m256i pair_mul_8  = _mm256_set1_epi16(0x0140);
  const __m256i pair_mul_16 = _mm256_set1_epi32(0x00011000);
  // Big-endian 24-bit words, twelve bytes per 128-bit lane.
  const __m256i be_shuffle = _mm256_setr_epi8(
      2, 1, 0, 6, 5, 4, 10, 9, 8, 14, 13, 12, -1, -1, -1, -1, 2, 1, 0, 6, 5, 4, 10, 9, 8, 14, 13, 12, -1, -1, -1, -1);

  // The six rows go to the six least significant bits of each symbol byte.
  __m256i rows[8];
  rows[0] = _mm256_setzero_si256();
  rows[1] = _mm256_setzero_si256();
  for (unsigned j = 0; j != 6; ++j) {
    rows[2 + j] = load_bits_x256(in, j * K + i);
  }
  __m256i sym[8];
  transpose_8x256(sym, rows);
  for (unsigned k = 0; k != 8; ++k) {
    __m256i words = _mm256_madd_epi16(_mm256_maddubs_epi16(sym[k], pair_mul_8), pair_mul_16);
    words         = _mm256_shuffle_epi8(words, be_shuffle);
    // The first store writes four bytes of padding that the second one overwrites. The second one is exact.
    span<uint8_t> out_words = out.subspan(24 * k, 24);
    __m128i       lane1     = _mm256_extracti128_si256(words, 1);
    _mm_storeu_si128(reinterpret_cast<__m128i*>(out_words.subspan(0, 16).data()), _mm256_castsi256_si128(words));
    _mm_storel_epi64(reinterpret_cast<__m128i*>(out_words.subspan(12, 8).data()), lane1);
    uint32_t last = static_cast<uint32_t>(_mm_extract_epi32(lane1, 2));
    std::memcpy(out_words.subspan(20, sizeof(last)).data(), &last, sizeof(last));
  }
}

/// \brief Transposes and packs a block of 256 symbols of 8 bits starting at symbol \c i into 256 bytes.
///
/// \note It is not inlined: inlined in interleave_bits_packed_gfni(), the 256-QAM interleaver is about 20% slower.
template <>
[[gnu::noinline]] void gfni_block<8>(span<uint8_t> out, span<const uint8_t> in, unsigned K, unsigned i)
{
  __m256i rows[8];
  for (unsigned j = 0; j != 8; ++j) {
    rows[j] = load_bits_x256(in, j * K + i);
  }
  __m256i sym[8];
  transpose_8x256(sym, rows);
  for (unsigned k = 0; k != 8; ++k) {
    _mm256_storeu_si256(reinterpret_cast<__m256i*>(out.subspan(32 * k, 32).data()), sym[k]);
  }
}

/// Transposes and packs a block of 256 symbols of 10 bits starting at symbol \c i into 320 bytes.
template <>
void gfni_block<10>(span<uint8_t> out, span<const uint8_t> in, unsigned K, unsigned i)
{
  // The two most significant bits of each symbol, in the two least significant bits of a byte.
  __m256i rows[8];
  for (unsigned j = 0; j != 6; ++j) {
    rows[j] = _mm256_setzero_si256();
  }
  rows[6] = load_bits_x256(in, i);
  rows[7] = load_bits_x256(in, K + i);
  __m256i hi[8];
  transpose_8x256(hi, rows);

  // The eight least significant bits of each symbol.
  for (unsigned j = 0; j != 8; ++j) {
    rows[j] = load_bits_x256(in, (j + 2) * K + i);
  }
  __m256i lo[8];
  transpose_8x256(lo, rows);

  for (unsigned k = 0; k != 8; ++k) {
    ldpc_rm_avx2::pack_qm10_x32(out.subspan(40 * k, 40), hi[k], lo[k]);
  }
}

/// \brief Carries out bit interleaving on packed bits with 8x8 bit matrix transpositions, in blocks of
/// gfni_block_nof_symbols symbols.
///
/// The last block is processed whole into a temporary buffer, so it reads up to gfni_block_nof_symbols bits past the
/// last row.
template <unsigned Qm>
static void interleave_bits_packed_gfni(bit_buffer& out, const bit_buffer& in)
{
  static constexpr unsigned block_nof_bytes = gfni_block_nof_symbols * Qm / 8;

  unsigned            K         = out.size() / Qm;
  span<const uint8_t> in_bytes  = in.get_buffer();
  span<uint8_t>       out_bytes = out.get_buffer();

  unsigned i = 0;
  for (unsigned i_end = (K / gfni_block_nof_symbols) * gfni_block_nof_symbols; i != i_end;
       i += gfni_block_nof_symbols) {
    gfni_block<Qm>(out_bytes.subspan(i * Qm / 8, block_nof_bytes), in_bytes, K, i);
  }

  unsigned nof_bits = (K - i) * Qm;
  if (nof_bits == 0) {
    return;
  }
  std::array<uint8_t, block_nof_bytes> last;
  gfni_block<Qm>(last, in_bytes, K, i);
  ocuduvec::copy(out_bytes.subspan(i * Qm / 8, nof_bits / 8), span<const uint8_t>(last).first(nof_bits / 8));
  unsigned nof_tail_bits = nof_bits % 8;
  if (nof_tail_bits != 0) {
    uint8_t tail_bits = last[nof_bits / 8] >> (8 - nof_tail_bits);
    out.insert(tail_bits, i * Qm + (nof_bits / 8) * 8, nof_tail_bits);
  }
}

void ldpc_rate_matcher_gfni::interleave_bits(bit_buffer& out, const bit_buffer& in) const
{
  switch (modulation_order) {
    case 2:
      interleave_bits_packed_pdep<2>(out, in);
      return;
    case 4:
      interleave_bits_packed_pdep<4>(out, in);
      return;
    case 6:
      interleave_bits_packed_gfni<6>(out, in);
      return;
    case 8:
      interleave_bits_packed_gfni<8>(out, in);
      return;
    case 10:
      interleave_bits_packed_gfni<10>(out, in);
      return;
    default:
      ocudu_assertion_failure("Invalid modulation order {}.", modulation_order);
  }
}
