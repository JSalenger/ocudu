// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "ldpc_rate_matcher_avx2.h"
#include "ldpc_rate_matcher_avx2_helpers.h"
#include "ocudu/support/math/endianess_convert.h"
#include <array>
#include <cstring>

using namespace ocudu;

/// \brief Reads 64 consecutive bits from an MSB-first packed buffer.
///
/// \param[in] data Packed bits, most significant bit first.
/// \param[in] pos  Position of the first bit to read.
/// \return The 64 bits, with the bit at \c pos in the most significant position.
/// \remark The nine bytes starting at byte <tt>pos / 8</tt> must be within \c data.
static uint64_t load_bits_msb(span<const uint8_t> data, unsigned pos)
{
  data           = data.subspan(pos / 8, sizeof(uint64_t) + 1);
  uint64_t word  = read_u64_be(data.first(sizeof(uint64_t)));
  unsigned shift = pos % 8;
  return (shift == 0) ? word : ((word << shift) | (data.back() >> (8 - shift)));
}

/// \brief Expands 32 bits into 32 bytes.
///
/// \param[in] bits Bits, most significant bit first.
/// \return Byte \c k is all ones if bit \c k of \c bits, counting from the most significant bit, is one, and zero
/// otherwise.
static __m256i expand_bits_x32(uint32_t bits)
{
  // Broadcast the four bytes, most significant byte first.
  __m256i v = _mm256_set1_epi32(static_cast<int>(htobe32(bits)));

  // Byte k takes the byte that holds bit k.
  const __m256i byte_index =
      _mm256_setr_epi8(0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2, 3, 3, 3, 3, 3, 3, 3, 3);
  v = _mm256_shuffle_epi8(v, byte_index);

  // Byte k tests bit k % 8 of its byte, most significant bit first.
  const __m256i bit_mask = _mm256_set1_epi64x(0x0102040810204080);
  return _mm256_cmpeq_epi8(_mm256_and_si256(v, bit_mask), bit_mask);
}

/// \brief Concatenates the bits of 32 symbols, one symbol per byte.
///
/// \param[in] in        Selected bits, most significant bit first, with padding.
/// \param[in] stride    Number of symbols \c K, the distance between the rows of \c in.
/// \param[in] i_symbol  Index of the first symbol.
/// \param[in] first_row First bit of the symbols to concatenate.
/// \param[in] last_row  Bit past the last bit of the symbols to concatenate.
/// \return Byte \c k holds bits <tt>[first_row, last_row)</tt> of symbol <tt>i_symbol + k</tt>, the first one in the
/// most significant position.
static __m256i
concatenate_rows_x32(span<const uint8_t> in, unsigned stride, unsigned i_symbol, unsigned first_row, unsigned last_row)
{
  // A row expanded to all ones is minus one, so subtracting it appends a one.
  __m256i symbols = _mm256_setzero_si256();
  for (unsigned j = first_row; j != last_row; ++j) {
    uint32_t row = static_cast<uint32_t>(load_bits_msb(in, j * stride + i_symbol) >> 32);
    symbols      = _mm256_sub_epi8(_mm256_add_epi8(symbols, symbols), expand_bits_x32(row));
  }
  return symbols;
}

/// \brief Interleaves a block of 32 symbols, as per TS38.212 Section 5.4.2.2.
///
/// \param[out] out         Destination of the <tt>4 * Qm</tt> bytes of the interleaved symbols.
/// \param[in]  in          Selected bits, most significant bit first, with padding.
/// \param[in]  nof_symbols Number of symbols \c K. Bit \c j of symbol \c i is the bit <tt>j * K + i</tt> of \c in.
/// \param[in]  i_symbol    Index of the first symbol of the block.
/// \remark Only the supported modulation orders are specialized.
template <unsigned Qm>
static void interleave_block_avx2(span<uint8_t> out, span<const uint8_t> in, unsigned nof_symbols, unsigned i_symbol);

template <>
void interleave_block_avx2<2>(span<uint8_t> out, span<const uint8_t> in, unsigned nof_symbols, unsigned i_symbol)
{
  // Merge symbol pairs into 4 bits, then pairs of pairs into bytes.
  __m256i v = _mm256_maddubs_epi16(concatenate_rows_x32(in, nof_symbols, i_symbol, 0, 2), _mm256_set1_epi16(0x0104));
  v         = _mm256_madd_epi16(v, _mm256_set1_epi32(0x00010010));

  // Take the least significant byte of each 32-bit word, four bytes per 128-bit lane.
  // clang-format off
  const __m256i byte_shuffle = _mm256_setr_epi8(0, 4, 8, 12, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
                                                0, 4, 8, 12, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1);
  // clang-format on
  v = _mm256_shuffle_epi8(v, byte_shuffle);

  std::array<uint32_t, 2> words = {static_cast<uint32_t>(_mm256_cvtsi256_si32(v)),
                                   static_cast<uint32_t>(_mm256_extract_epi32(v, 4))};
  std::memcpy(out.first(sizeof(words)).data(), words.data(), sizeof(words));
}

template <>
void interleave_block_avx2<4>(span<uint8_t> out, span<const uint8_t> in, unsigned nof_symbols, unsigned i_symbol)
{
  // Merge symbol pairs into bytes.
  __m256i v = _mm256_maddubs_epi16(concatenate_rows_x32(in, nof_symbols, i_symbol, 0, 4), _mm256_set1_epi16(0x0110));
  v         = _mm256_packus_epi16(v, v);
  v         = _mm256_permute4x64_epi64(v, _MM_SHUFFLE(3, 1, 2, 0));
  _mm_storeu_si128(reinterpret_cast<__m128i*>(out.first(16).data()), _mm256_castsi256_si128(v));
}

template <>
void interleave_block_avx2<6>(span<uint8_t> out, span<const uint8_t> in, unsigned nof_symbols, unsigned i_symbol)
{
  // Merge symbol pairs into 12 bits, then pairs of pairs into 24 bits.
  __m256i v = _mm256_maddubs_epi16(concatenate_rows_x32(in, nof_symbols, i_symbol, 0, 6), _mm256_set1_epi16(0x0140));
  v         = _mm256_madd_epi16(v, _mm256_set1_epi32(0x00011000));

  // Write the three bytes of each 24-bit word in big-endian order, twelve bytes per 128-bit lane.
  // clang-format off
  const __m256i be_shuffle = _mm256_setr_epi8(2, 1, 0, 6, 5, 4, 10, 9, 8, 14, 13, 12, -1, -1, -1, -1,
                                              2, 1, 0, 6, 5, 4, 10, 9, 8, 14, 13, 12, -1, -1, -1, -1);
  // clang-format on
  v = _mm256_shuffle_epi8(v, be_shuffle);

  // The second store overwrites the padding of the first one, and the last one writes nothing past the 24 bytes.
  __m128i high = _mm256_extracti128_si256(v, 1);
  _mm_storeu_si128(reinterpret_cast<__m128i*>(out.subspan(0, 16).data()), _mm256_castsi256_si128(v));
  _mm_storel_epi64(reinterpret_cast<__m128i*>(out.subspan(12, 8).data()), high);
  uint32_t last = static_cast<uint32_t>(_mm_extract_epi32(high, 2));
  std::memcpy(out.subspan(20, sizeof(last)).data(), &last, sizeof(last));
}

template <>
void interleave_block_avx2<8>(span<uint8_t> out, span<const uint8_t> in, unsigned nof_symbols, unsigned i_symbol)
{
  // Each symbol is a byte.
  _mm256_storeu_si256(reinterpret_cast<__m256i*>(out.first(32).data()),
                      concatenate_rows_x32(in, nof_symbols, i_symbol, 0, 8));
}

template <>
void interleave_block_avx2<10>(span<uint8_t> out, span<const uint8_t> in, unsigned nof_symbols, unsigned i_symbol)
{
  // The two most significant bits and the eight least significant bits of each symbol, in separate bytes.
  ldpc_rm_avx2::pack_qm10_x32(out,
                              concatenate_rows_x32(in, nof_symbols, i_symbol, 0, 2),
                              concatenate_rows_x32(in, nof_symbols, i_symbol, 2, 10));
}

/// \brief Interleaves the symbols in blocks of 32, as per TS38.212 Section 5.4.2.2.
///
/// \param[out] out         Interleaved bits, most significant bit first.
/// \param[in]  in          Selected bits, most significant bit first, with padding.
/// \param[in]  nof_symbols Number of symbols \c K. Bit \c j of symbol \c i is the bit <tt>j * K + i</tt> of \c in.
/// \return The number of interleaved symbols, a multiple of 32.
template <unsigned Qm>
static unsigned interleave_bits_avx2(span<uint8_t> out, span<const uint8_t> in, unsigned nof_symbols)
{
  // Each block of 32 symbols fills 4 * Qm bytes.
  static constexpr unsigned block_nof_bytes = 4 * Qm;

  unsigned i_symbol = 0;
  for (unsigned i_symbol_end = (nof_symbols / 32) * 32; i_symbol != i_symbol_end; i_symbol += 32) {
    interleave_block_avx2<Qm>(out.subspan(i_symbol * Qm / 8, block_nof_bytes), in, nof_symbols, i_symbol);
  }
  return i_symbol;
}

void ldpc_rate_matcher_avx2::interleave_bits(bit_buffer& out, const bit_buffer& in) const
{
  unsigned            nof_symbols = out.size() / modulation_order;
  span<const uint8_t> in_bytes    = in.get_buffer();
  span<uint8_t>       out_bytes   = out.get_buffer();

  unsigned nof_interleaved = 0;
  switch (modulation_order) {
    case 2:
      nof_interleaved = interleave_bits_avx2<2>(out_bytes, in_bytes, nof_symbols);
      break;
    case 4:
      nof_interleaved = interleave_bits_avx2<4>(out_bytes, in_bytes, nof_symbols);
      break;
    case 6:
      nof_interleaved = interleave_bits_avx2<6>(out_bytes, in_bytes, nof_symbols);
      break;
    case 8:
      nof_interleaved = interleave_bits_avx2<8>(out_bytes, in_bytes, nof_symbols);
      break;
    case 10:
    default:
      nof_interleaved = interleave_bits_avx2<10>(out_bytes, in_bytes, nof_symbols);
      break;
  }

  // The generic implementation interleaves the symbols that do not fill a block.
  if (nof_interleaved != nof_symbols) {
    interleave_bits_generic(out, in, nof_interleaved);
  }
}
