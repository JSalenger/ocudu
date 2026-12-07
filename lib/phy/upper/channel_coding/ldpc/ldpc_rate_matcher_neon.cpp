// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "ldpc_rate_matcher_neon.h"
#include "ocudu/support/math/endianess_convert.h"
#include <arm_neon.h>
#include <array>

using namespace ocudu;

/// Number of symbols of a block of the NEON interleaver, the number of bits of a row read at a time.
static constexpr unsigned block_nof_symbols = 64;

/// Bits of a block of 64 symbols, one bit per byte: byte \c k of vector \c v belongs to symbol <tt>16 * v + k</tt>.
using block_bytes = std::array<uint8x16_t, 4>;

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

/// \brief Expands 64 bits into 64 bytes.
///
/// \param[in] bits Bits, most significant bit first.
/// \return Byte \c k of vector \c v is all ones if bit <tt>16 * v + k</tt> of \c bits, counting from the most
/// significant bit, is one, and zero otherwise.
static block_bytes expand_bits_x64(uint64_t bits)
{
  // The eight bytes, most significant byte first.
  uint8x16_t bytes = vreinterpretq_u8_u64(vdupq_n_u64(htobe64(bits)));

  // Byte k tests bit k % 8 of its byte, most significant bit first.
  const uint8x16_t bit_mask = vreinterpretq_u8_u64(vdupq_n_u64(0x0102040810204080));

  // Vector v takes the bytes 2 * v and 2 * v + 1, eight times each.
  block_bytes expanded;
  for (unsigned v = 0; v != expanded.size(); ++v) {
    uint8x16_t byte_index = vcombine_u8(vdup_n_u8(2 * v), vdup_n_u8(2 * v + 1));
    expanded[v]           = vtstq_u8(vqtbl1q_u8(bytes, byte_index), bit_mask);
  }
  return expanded;
}

/// \brief Concatenates the bits of 64 symbols, one symbol per byte.
///
/// \param[in] in        Selected bits, most significant bit first, with padding.
/// \param[in] stride    Number of symbols \c K, the distance between the rows of \c in.
/// \param[in] i_symbol  Index of the first symbol.
/// \param[in] first_row First bit of the symbols to concatenate.
/// \param[in] last_row  Bit past the last bit of the symbols to concatenate.
/// \return Byte \c k of vector \c v holds bits <tt>[first_row, last_row)</tt> of symbol <tt>i_symbol + 16 * v + k</tt>,
/// the first one in the most significant position.
static block_bytes
concatenate_rows_x64(span<const uint8_t> in, unsigned stride, unsigned i_symbol, unsigned first_row, unsigned last_row)
{
  block_bytes symbols;
  symbols.fill(vdupq_n_u8(0));
  for (unsigned j = first_row; j != last_row; ++j) {
    block_bytes row = expand_bits_x64(load_bits_msb(in, j * stride + i_symbol));
    // A row expanded to all ones is minus one, so subtracting it appends a one.
    for (unsigned v = 0; v != symbols.size(); ++v) {
      symbols[v] = vsubq_u8(vaddq_u8(symbols[v], symbols[v]), row[v]);
    }
  }
  return symbols;
}

/// \brief Separates 64 symbols in four streams.
///
/// \param[in] symbols Symbols, one per byte.
/// \return Vector \c n holds the symbols <tt>4 * k + n</tt>, for \c k from 0 to 15.
static block_bytes deinterleave_x4(const block_bytes& symbols)
{
  // Even and odd symbols of the first and the second halves.
  uint8x16_t even_0 = vuzp1q_u8(symbols[0], symbols[1]);
  uint8x16_t odd_0  = vuzp2q_u8(symbols[0], symbols[1]);
  uint8x16_t even_1 = vuzp1q_u8(symbols[2], symbols[3]);
  uint8x16_t odd_1  = vuzp2q_u8(symbols[2], symbols[3]);
  return {vuzp1q_u8(even_0, even_1), vuzp1q_u8(odd_0, odd_1), vuzp2q_u8(even_0, even_1), vuzp2q_u8(odd_0, odd_1)};
}

/// \brief Indices of the table lookups that interleave five vectors of 16 bytes.
///
/// Byte \c t of output vector \c m is byte \c k of input vector \c n, with <tt>16 * m + t = 5 * k + n</tt>. Entry
/// <tt>[0][m]</tt> indexes the first four input vectors, and entry <tt>[1][m]</tt> indexes the fifth one. The indices
/// of the bytes that come from the other table are out of range.
static constexpr std::array<std::array<std::array<uint8_t, 16>, 5>, 2> interleave_x5_indices = []() {
  std::array<std::array<std::array<uint8_t, 16>, 5>, 2> indices = {};
  for (unsigned m = 0; m != 5; ++m) {
    for (unsigned t = 0; t != 16; ++t) {
      unsigned q       = 16 * m + t;
      unsigned n       = q % 5;
      unsigned k       = q / 5;
      indices[0][m][t] = (n < 4) ? static_cast<uint8_t>(16 * n + k) : 0xff;
      indices[1][m][t] = (n == 4) ? static_cast<uint8_t>(k) : 0xff;
    }
  }
  return indices;
}();

/// \brief Interleaves a block of 64 symbols, as per TS38.212 Section 5.4.2.2.
///
/// \param[out] out         Destination of the <tt>8 * Qm</tt> bytes of the interleaved symbols.
/// \param[in]  in          Selected bits, most significant bit first, with padding.
/// \param[in]  nof_symbols Number of symbols \c K. Bit \c j of symbol \c i is the bit <tt>j * K + i</tt> of \c in.
/// \param[in]  i_symbol    Index of the first symbol of the block.
/// \remark Only the supported modulation orders are specialized.
template <unsigned Qm>
static void interleave_block_neon(span<uint8_t> out, span<const uint8_t> in, unsigned nof_symbols, unsigned i_symbol);

template <>
void interleave_block_neon<2>(span<uint8_t> out, span<const uint8_t> in, unsigned nof_symbols, unsigned i_symbol)
{
  block_bytes symbols = concatenate_rows_x64(in, nof_symbols, i_symbol, 0, 2);

  // Merge symbol pairs into 4 bits, then pairs of pairs into bytes. The shift and insert puts the first symbol of each
  // pair in the most significant bits.
  std::array<uint8x16_t, 2> pairs;
  for (unsigned p = 0; p != pairs.size(); ++p) {
    pairs[p] =
        vsliq_n_u8(vuzp2q_u8(symbols[2 * p], symbols[2 * p + 1]), vuzp1q_u8(symbols[2 * p], symbols[2 * p + 1]), 2);
  }
  vst1q_u8(out.first(16).data(), vsliq_n_u8(vuzp2q_u8(pairs[0], pairs[1]), vuzp1q_u8(pairs[0], pairs[1]), 4));
}

template <>
void interleave_block_neon<4>(span<uint8_t> out, span<const uint8_t> in, unsigned nof_symbols, unsigned i_symbol)
{
  block_bytes symbols = concatenate_rows_x64(in, nof_symbols, i_symbol, 0, 4);

  // Merge symbol pairs into bytes, the first symbol of each pair in the most significant bits.
  for (unsigned p = 0; p != 2; ++p) {
    uint8x16_t bytes =
        vsliq_n_u8(vuzp2q_u8(symbols[2 * p], symbols[2 * p + 1]), vuzp1q_u8(symbols[2 * p], symbols[2 * p + 1]), 4);
    vst1q_u8(out.subspan(16 * p, 16).data(), bytes);
  }
}

template <>
void interleave_block_neon<6>(span<uint8_t> out, span<const uint8_t> in, unsigned nof_symbols, unsigned i_symbol)
{
  // Four symbols of six bits fill three bytes: s0 s0 s0 s0 s0 s0 s1 s1 | s1 s1 s1 s1 s2 s2 s2 s2 | s2 s2 s3 s3 s3 s3 s3
  // s3.
  block_bytes  s     = deinterleave_x4(concatenate_rows_x64(in, nof_symbols, i_symbol, 0, 6));
  uint8x16x3_t bytes = {{vorrq_u8(vshlq_n_u8(s[0], 2), vshrq_n_u8(s[1], 4)),
                         vorrq_u8(vshlq_n_u8(s[1], 4), vshrq_n_u8(s[2], 2)),
                         vorrq_u8(vshlq_n_u8(s[2], 6), s[3])}};

  // The structure store interleaves the three byte streams.
  vst3q_u8(out.first(48).data(), bytes);
}

template <>
void interleave_block_neon<8>(span<uint8_t> out, span<const uint8_t> in, unsigned nof_symbols, unsigned i_symbol)
{
  // Each symbol is a byte.
  block_bytes symbols = concatenate_rows_x64(in, nof_symbols, i_symbol, 0, 8);
  for (unsigned v = 0; v != symbols.size(); ++v) {
    vst1q_u8(out.subspan(16 * v, 16).data(), symbols[v]);
  }
}

template <>
void interleave_block_neon<10>(span<uint8_t> out, span<const uint8_t> in, unsigned nof_symbols, unsigned i_symbol)
{
  // The two most significant bits and the eight least significant bits of each symbol, in four streams.
  block_bytes hi = deinterleave_x4(concatenate_rows_x64(in, nof_symbols, i_symbol, 0, 2));
  block_bytes lo = deinterleave_x4(concatenate_rows_x64(in, nof_symbols, i_symbol, 2, 10));

  // Four symbols of ten bits fill five bytes.
  uint8x16x4_t bytes = {{
      vorrq_u8(vshlq_n_u8(hi[0], 6), vshrq_n_u8(lo[0], 2)),
      vorrq_u8(vorrq_u8(vshlq_n_u8(lo[0], 6), vshlq_n_u8(hi[1], 4)), vshrq_n_u8(lo[1], 4)),
      vorrq_u8(vorrq_u8(vshlq_n_u8(lo[1], 4), vshlq_n_u8(hi[2], 2)), vshrq_n_u8(lo[2], 6)),
      vorrq_u8(vshlq_n_u8(lo[2], 2), hi[3]),
  }};
  uint8x16_t   last  = lo[3];

  // Interleave the five byte streams with table lookups: the first four streams form one table, and the lookup in the
  // fifth one keeps the bytes that the first lookup set.
  for (unsigned m = 0; m != 5; ++m) {
    uint8x16_t interleaved = vqtbl4q_u8(bytes, vld1q_u8(interleave_x5_indices[0][m].data()));
    interleaved            = vqtbx1q_u8(interleaved, last, vld1q_u8(interleave_x5_indices[1][m].data()));
    vst1q_u8(out.subspan(16 * m, 16).data(), interleaved);
  }
}

/// \brief Interleaves the symbols in blocks of 64, as per TS38.212 Section 5.4.2.2.
///
/// \param[out] out         Interleaved bits, most significant bit first.
/// \param[in]  in          Selected bits, most significant bit first, with padding.
/// \param[in]  nof_symbols Number of symbols \c K. Bit \c j of symbol \c i is the bit <tt>j * K + i</tt> of \c in.
/// \return The number of interleaved symbols, a multiple of 64.
template <unsigned Qm>
static unsigned interleave_bits_neon(span<uint8_t> out, span<const uint8_t> in, unsigned nof_symbols)
{
  // Each block of 64 symbols fills 8 * Qm bytes.
  static constexpr unsigned block_nof_bytes = block_nof_symbols * Qm / 8;

  unsigned i_symbol = 0;
  for (unsigned i_symbol_end = (nof_symbols / block_nof_symbols) * block_nof_symbols; i_symbol != i_symbol_end;
       i_symbol += block_nof_symbols) {
    interleave_block_neon<Qm>(out.subspan(i_symbol * Qm / 8, block_nof_bytes), in, nof_symbols, i_symbol);
  }
  return i_symbol;
}

void ldpc_rate_matcher_neon::interleave_bits(bit_buffer& out, const bit_buffer& in) const
{
  unsigned            nof_symbols = out.size() / modulation_order;
  span<const uint8_t> in_bytes    = in.get_buffer();
  span<uint8_t>       out_bytes   = out.get_buffer();

  unsigned nof_interleaved = 0;
  switch (modulation_order) {
    case 2:
      nof_interleaved = interleave_bits_neon<2>(out_bytes, in_bytes, nof_symbols);
      break;
    case 4:
      nof_interleaved = interleave_bits_neon<4>(out_bytes, in_bytes, nof_symbols);
      break;
    case 6:
      nof_interleaved = interleave_bits_neon<6>(out_bytes, in_bytes, nof_symbols);
      break;
    case 8:
      nof_interleaved = interleave_bits_neon<8>(out_bytes, in_bytes, nof_symbols);
      break;
    case 10:
    default:
      nof_interleaved = interleave_bits_neon<10>(out_bytes, in_bytes, nof_symbols);
      break;
  }

  // The generic implementation interleaves the symbols that do not fill a block.
  if (nof_interleaved != nof_symbols) {
    interleave_bits_generic(out, in, nof_interleaved);
  }
}
