// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "ldpc_rate_matcher_impl.h"
#include "ldpc_luts_impl.h"
#include "ocudu/adt/interval.h"
#include "ocudu/ocuduvec/bit.h"
#include "ocudu/support/math/endianess_convert.h"
#include "ocudu/support/math/math_utils.h"
#include "ocudu/support/ocudu_assert.h"
#include <algorithm>
#include <cstring>

using namespace ocudu;
using namespace ocudu::ldpc;

static constexpr std::array<double, 4> shift_factor_bg1 = {0, 17, 33, 56};
static constexpr std::array<double, 4> shift_factor_bg2 = {0, 13, 25, 43};

void ldpc_rate_matcher_impl::init(const codeblock_metadata& cfg, unsigned block_length, unsigned rm_length)
{
  ocudu_assert((cfg.tb_common.rv >= 0) && (cfg.tb_common.rv <= 3), "RV should an integer between 0 and 3.");
  rv               = cfg.tb_common.rv;
  modulation_order = get_bits_per_symbol(cfg.tb_common.mod);
  base_graph       = cfg.tb_common.base_graph;
  nof_filler_bits  = cfg.cb_specific.nof_filler_bits;

  if (cfg.tb_common.Nref > 0) {
    buffer_length = std::min(cfg.tb_common.Nref, block_length);
  } else {
    buffer_length = block_length;
  }

  // The output size cannot be larger than the maximum rate-matched codeblock length.
  ocudu_assert(rm_length <= MAX_CODEBLOCK_RM_SIZE,
               "The length of the rate-matched codeblock is {} but it shouldn't be more than {}.",
               rm_length,
               MAX_CODEBLOCK_RM_SIZE);

  // The output size must be a multiple of the modulation order.
  ocudu_assert(rm_length % modulation_order == 0, "The output length should be a multiple of the modulation order.");

  // Compute shift_k0 according to TS38.212 Table 5.4.2.1-2.
  span<const double> shift_factor;
  unsigned           BG_N_short = 0;
  unsigned           BG_K       = 0;
  if ((block_length % BG1_N_SHORT) == 0) {
    // input is a BG1 codeblock
    shift_factor = shift_factor_bg1;
    BG_N_short   = BG1_N_SHORT;
    BG_K         = BG1_N_FULL - BG1_M;
  } else if ((block_length % BG2_N_SHORT) == 0) {
    // input is a BG2 codeblock
    shift_factor = shift_factor_bg2;
    BG_N_short   = BG2_N_SHORT;
    BG_K         = BG2_N_FULL - BG2_M;
  } else {
    ocudu_assert(false, "LDPC rate matching: invalid input length.");
  }
  uint16_t lifting_size = block_length / BG_N_short;
  ocudu_assert(get_lifting_index(static_cast<lifting_size_t>(lifting_size)) != VOID_LIFTSIZE,
               "LDPC rate matching: invalid input length.");

  // Recall that 2 * lifting_size systematic bits are shortened out of the codeblock.
  nof_systematic_bits = (BG_K - 2) * lifting_size;
  ocudu_assert(cfg.cb_specific.nof_filler_bits < nof_systematic_bits,
               "LDPC rate matching: invalid number of filler bits.");
  nof_filler_bits = cfg.cb_specific.nof_filler_bits;

  ocudu_assert(get_lifting_index(static_cast<lifting_size_t>(lifting_size)) != VOID_LIFTSIZE,
               "LDPC rate matching: invalid input length.");
  double tmp = (shift_factor[rv] * buffer_length) / block_length;
  shift_k0   = static_cast<uint16_t>(std::floor(tmp)) * lifting_size;
}

void ldpc_rate_matcher_impl::rate_match(bit_buffer&                output,
                                        const ldpc_encoder_buffer& input,
                                        const codeblock_metadata&  cfg)
{
  init(cfg, input.get_codeblock_length(), output.size());

  // With one bit per symbol, the interleaver is the identity.
  if (modulation_order == 1) {
    select_bits_packed(output, input);
    return;
  }

  static_bit_buffer<MAX_CODEBLOCK_RM_SIZE> selected(output.size());
  select_bits_packed(selected, input);
  interleave_bits(output, selected);
}

void ldpc_rate_matcher_impl::select_bits_packed(bit_buffer& out, const ldpc_encoder_buffer& in) const
{
  unsigned output_length = out.size();
  unsigned out_index     = 0;
  unsigned in_index      = shift_k0;

  interval<unsigned> filler_bits_range(nof_systematic_bits - nof_filler_bits, nof_systematic_bits);

  // The selected sequence repeats every time the circular buffer is read once, that is, every period_length bits. When
  // the filler bits straddle the end of the circular buffer, the chunks read past it and there is no such period, so
  // the whole sequence is read chunk by chunk.
  bool is_periodic = filler_bits_range.empty() || (filler_bits_range.stop() <= buffer_length) ||
                     (filler_bits_range.start() >= buffer_length);
  unsigned period_length = buffer_length;
  if (filler_bits_range.stop() <= buffer_length) {
    period_length -= filler_bits_range.length();
  }
  unsigned nof_read_bits = is_periodic ? std::min(output_length, period_length) : output_length;

  while (out_index < nof_read_bits) {
    if (filler_bits_range.contains(in_index)) {
      in_index = filler_bits_range.stop();
    }

    // Stop the chunk at the first filler bit.
    interval<unsigned> input_chunk_range(in_index, buffer_length);
    if (!filler_bits_range.empty() && input_chunk_range.contains(filler_bits_range.start())) {
      input_chunk_range = {in_index, filler_bits_range.start()};
    }

    unsigned count = std::min(input_chunk_range.length(), nof_read_bits - out_index);
    if (out_index % 8 == 0) {
      // The chunk starts at a byte boundary of the output and is written in place.
      bit_buffer chunk = out.last(out.size() - out_index).first(count);
      in.write_codeblock(chunk, in_index);
    } else {
      // Otherwise, the chunk is read into a temporary buffer and copied to its bit position.
      static_bit_buffer<ldpc::MAX_CODEBLOCK_SIZE> chunk(count);
      in.write_codeblock(chunk, in_index);
      ocuduvec::copy_offset(out, out_index, chunk, 0, count);
    }
    out_index += count;

    in_index = (in_index + count) % buffer_length;
  }

  // Repeat the first period, doubling the copied length each time.
  while (out_index < output_length) {
    unsigned count = std::min(out_index, output_length - out_index);
    ocuduvec::copy_offset(out, out_index, out, 0, count);
    out_index += count;
  }
}

/// \brief Reads 64 consecutive bits from an MSB-first packed buffer.
///
/// \param[in] data Packed bits, most significant bit first.
/// \param[in] pos  Position of the first bit to read.
/// \return The 64 bits, with the bit at \c pos in the most significant position.
/// \remark The bytes that hold the bits <tt>[pos, pos + 64)</tt> must be within \c data.
static uint64_t load_bits_msb(span<const uint8_t> data, unsigned pos)
{
  uint64_t word  = read_u64_be(data.subspan(pos / 8, sizeof(uint64_t)));
  unsigned shift = pos % 8;
  if (shift == 0) {
    return word;
  }
  return (word << shift) | (data[pos / 8 + sizeof(uint64_t)] >> (8 - shift));
}

/// \brief Reads up to 64 consecutive bits from an MSB-first packed buffer.
///
/// \param[in] data Packed bits, most significant bit first.
/// \param[in] pos  Position of the first bit to read, within \c data.
/// \return The 64 bits, with the bit at \c pos in the most significant position. The bits past \c data are zero.
static uint64_t load_bits_msb_bounded(span<const uint8_t> data, unsigned pos)
{
  if (pos + 64 <= data.size() * 8) {
    return load_bits_msb(data, pos);
  }

  // Copy the available bytes to a zero-padded buffer.
  std::array<uint8_t, sizeof(uint64_t) + 1> padded    = {};
  span<const uint8_t>                       available = data.last(data.size() - pos / 8);
  std::copy(available.begin(), available.end(), padded.begin());
  return load_bits_msb(padded, pos % 8);
}

/// \brief Writes the most significant bytes of \c word, most significant byte first.
///
/// Unlike write_u64_be(), it writes fewer than eight bytes, so it does not write past the end of the output.
///
/// \param[out] data Destination, of up to eight bytes. Its size is the number of bytes written.
/// \param[in]  word Bytes to write, from the most significant one.
static void store_bytes_msb(span<uint8_t> data, uint64_t word)
{
  ocudu_assert(data.size() <= sizeof(word), "Cannot write {} bytes of a 64-bit word.", data.size());
  word = htobe64(word);
  std::memcpy(data.data(), &word, data.size());
}

/// \brief Transposes an 8x8 byte matrix.
///
/// Row \c r of the matrix is <tt>m[r]</tt> and column \c c is byte \c c of each row, counting from the most significant
/// byte.
///
/// \param[in,out] m The eight rows of the matrix, transposed in place.
static inline void transpose_bytes_8x8(span<uint64_t> m)
{
  ocudu_assert(m.size() == 8, "The matrix has {} rows instead of eight.", m.size());

  // Swaps the off-diagonal blocks of the rows r and r + distance with a delta swap: the bytes of row r selected by
  // low_mask are exchanged with the bytes of row r + distance selected by low_mask << (8 * distance).
  auto delta_swap = [&m](unsigned r, unsigned distance, uint64_t low_mask) {
    unsigned shift = 8 * distance;
    uint64_t t     = ((m[r + distance] >> shift) ^ m[r]) & low_mask;
    m[r] ^= t;
    m[r + distance] ^= t << shift;
  };

  // Swap the 4x4 blocks, then the 2x2 blocks within them, then the single bytes within those.
  for (unsigned r : {0, 1, 2, 3}) {
    delta_swap(r, 4, 0x00000000ffffffff);
  }
  for (unsigned r : {0, 1, 4, 5}) {
    delta_swap(r, 2, 0x0000ffff0000ffff);
  }
  for (unsigned r : {0, 2, 4, 6}) {
    delta_swap(r, 1, 0x00ff00ff00ff00ff);
  }
}

/// \brief Transposes an 8x8 bit matrix.
///
/// Row \c r of the matrix is byte \c r of \c x and column \c c is bit \c c of each byte, counting from the most
/// significant bit and byte.
static uint64_t transpose_bits_8x8(uint64_t x)
{
  uint64_t t = (x ^ (x >> 7)) & 0x00aa00aa00aa00aa;
  x          = x ^ t ^ (t << 7);
  t          = (x ^ (x >> 14)) & 0x0000cccc0000cccc;
  x          = x ^ t ^ (t << 14);
  t          = (x ^ (x >> 28)) & 0x00000000f0f0f0f0;
  x          = x ^ t ^ (t << 28);
  return x;
}

/// \brief Gathers 64 symbols of \c Qm bits in eight groups of eight symbols.
///
/// \tparam Qm      Modulation order, that is, the number of rows. Symbols of ten bits are gathered in two parts, of two
///                 and eight bits.
/// \tparam Bounded Whether the 64 bits of a row can go past the end of \c in. The missing bits are zero.
/// \param[out] groups    Byte \c j of group \c g holds bits <tt>[8 * g, 8 * g + 8)</tt> of row \c j, counting from the
///                       most significant byte and bit. The bytes of the rows past \c Qm are zero.
/// \param[in]  in        Packed bits of the rows.
/// \param[in]  first_bit Position in \c in of the first symbol of the first row.
/// \param[in]  stride    Distance between the rows in \c in.
template <unsigned Qm, bool Bounded = false>
static void gather_groups(span<uint64_t> groups, span<const uint8_t> in, unsigned first_bit, unsigned stride)
{
  static_assert(Qm <= 8, "A group holds up to eight rows.");
  ocudu_assert(groups.size() == 8, "There are {} groups instead of eight.", groups.size());
  for (unsigned j = 0; j != Qm; ++j) {
    if constexpr (Bounded) {
      groups[j] = load_bits_msb_bounded(in, first_bit + j * stride);
    } else {
      groups[j] = load_bits_msb(in, first_bit + j * stride);
    }
  }
  for (unsigned j = Qm; j != 8; ++j) {
    groups[j] = 0;
  }
  transpose_bytes_8x8(groups);
}

/// \brief Interleaves a group of eight symbols of at most eight bits.
///
/// \param[out] out     Destination of the \c Qm bytes of the eight interleaved symbols.
/// \param[in]  symbols Byte \c k holds symbol \c k in its \c Qm most significant bits, counting from the most
///                     significant byte. It is the bit transposition of a group gathered by gather_groups().
template <unsigned Qm>
static void interleave_group(span<uint8_t> out, uint64_t symbols)
{
  static_assert(Qm <= 8, "The modulation order exceeds eight bits.");

  if (Qm == 8) {
    store_bytes_msb(out.first(Qm), symbols);
    return;
  }

  // Concatenate the symbols.
  uint64_t word = 0;
  for (unsigned k = 0; k != 8; ++k) {
    uint64_t symbol = (symbols >> (64 - 8 * k - Qm)) & ((1U << Qm) - 1);
    word |= symbol << (64 - Qm * (k + 1));
  }
  store_bytes_msb(out.first(Qm), word);
}

/// \brief Interleaves a group of eight symbols of ten bits.
///
/// \param[out] out Destination of the ten bytes of the eight interleaved symbols.
/// \param[in]  hi  Byte \c k holds the two most significant bits of symbol \c k in its two most significant bits.
/// \param[in]  lo  Byte \c k holds the eight least significant bits of symbol \c k.
static void interleave_group_qm10(span<uint8_t> out, uint64_t hi, uint64_t lo)
{
  // Concatenate the symbols, four (five bytes) at a time.
  for (unsigned i_half = 0; i_half != 2; ++i_half) {
    uint64_t word = 0;
    for (unsigned k = 4 * i_half, k_end = k + 4; k != k_end; ++k) {
      uint64_t symbol = (((hi >> (62 - 8 * k)) & 0x3) << 8) | ((lo >> (56 - 8 * k)) & 0xff);
      word            = (word << 10) | symbol;
    }
    store_bytes_msb(out.subspan(5 * i_half, 5), word << 24);
  }
}

/// \brief Carries out bit interleaving on packed bits, as per TS38.212 Section 5.4.2.2.
///
/// Bit \c j of symbol \c i is the bit <tt>j * K + i</tt> of \c in, where \c K is the number of symbols. The symbols are
/// read sixty-four at a time, one word per row, and interleaved in groups of eight. The last word, of fewer than 64
/// symbols, is read with zero padding past the end of \c in.
///
/// \param[out] out            Sequence of interleaved bits.
/// \param[in]  in             Sequence of selected bits.
template <unsigned Qm>
static void interleave_bits_Qm(bit_buffer& out, const bit_buffer& in)
{
  static_assert((Qm % 2 == 0) && (Qm <= 8), "Invalid modulation order.");

  unsigned                nof_symbols = out.size() / Qm;
  std::array<uint64_t, 8> groups;

  // Full words: the 64 bits of each row are within the selected bits and the eight groups are complete.
  unsigned i_word = 0;
  for (unsigned end = (nof_symbols / 64) * 64; i_word != end; i_word += 64) {
    gather_groups<Qm>(groups, in.get_buffer(), i_word, nof_symbols);

    // Transpose the bits of each group, so that byte k holds the bits of symbol k. The independent transpositions are
    // in a loop of their own so that the compiler can vectorize them.
    for (uint64_t& group : groups) {
      group = transpose_bits_8x8(group);
    }

    // Groups of eight symbols start at a byte boundary of the output.
    for (unsigned i_group = 0; i_group != 8; ++i_group) {
      unsigned i_symbol = i_word + 8 * i_group;
      interleave_group<Qm>(out.get_buffer().subspan(i_symbol * Qm / 8, Qm), groups[i_group]);
    }
  }

  // .
  if (i_word == nof_symbols) {
    return;
  }

  // Last word: the reads of the last rows go past the selected bits and are padded with zeros. The bits past the end
  // of a row only affect symbols that are not written.
  gather_groups<Qm, true>(groups, in.get_buffer(), i_word, nof_symbols);

  // Transpose the bits of each group, so that byte k holds the bits of symbol k. The independent transpositions are
  // in a loop of their own so that the compiler can vectorize them.
  for (uint64_t& group : groups) {
    group = transpose_bits_8x8(group);
  }

  unsigned nof_groups = divide_ceil(nof_symbols - i_word, 8U);
  for (unsigned i_group = 0; i_group != nof_groups; ++i_group) {
    // Groups of eight symbols start at a byte boundary of the output.
    unsigned i_symbol = i_word + 8 * i_group;
    if (nof_symbols - i_symbol >= 8) {
      interleave_group<Qm>(out.get_buffer().subspan(i_symbol * Qm / 8, Qm), groups[i_group]);
      continue;
    }

    // The last group is incomplete: only its first symbols are written.
    std::array<uint8_t, Qm> last_group;
    interleave_group<Qm>(last_group, groups[i_group]);
    ocuduvec::copy_offset(out, i_symbol * Qm, bit_buffer::from_bytes(last_group), 0, (nof_symbols - i_symbol) * Qm);
  }
}

/// \brief Carries out bit interleaving on packed bits for 1024-QAM, as per TS38.212 Section 5.4.2.2.
///
/// The two most significant bits and the eight least significant bits of the symbols are gathered and transposed
/// separately, as a group holds up to eight rows.
template <>
void interleave_bits_Qm<10>(bit_buffer& out, const bit_buffer& in)
{
  static constexpr unsigned Qm          = 10;
  unsigned                  nof_symbols = out.size() / Qm;
  std::array<uint64_t, 8>   groups_hi;
  std::array<uint64_t, 8>   groups_lo;

  // Full words: the 64 bits of each row are within the selected bits and the eight groups are complete.
  unsigned i_word = 0;
  for (unsigned end = (nof_symbols / 64) * 64; i_word != end; i_word += 64) {
    gather_groups<2>(groups_hi, in.get_buffer(), i_word, nof_symbols);
    gather_groups<8>(groups_lo, in.get_buffer(), i_word + 2 * nof_symbols, nof_symbols);

    // Transpose the bits of each group, so that byte k holds the bits of symbol k. The independent transpositions are
    // in a loop of their own so that the compiler can vectorize them.
    for (uint64_t& group : groups_hi) {
      group = transpose_bits_8x8(group);
    }
    for (uint64_t& group : groups_lo) {
      group = transpose_bits_8x8(group);
    }

    // Groups of eight symbols start at a byte boundary of the output.
    for (unsigned i_group = 0; i_group != 8; ++i_group) {
      unsigned i_symbol = i_word + 8 * i_group;
      interleave_group_qm10(out.get_buffer().subspan(i_symbol * Qm / 8, Qm), groups_hi[i_group], groups_lo[i_group]);
    }
  }

  if (i_word == nof_symbols) {
    return;
  }

  // Last word: the reads of the last rows go past the selected bits and are padded with zeros. The bits past the end
  // of a row only affect symbols that are not written.
  gather_groups<2, true>(groups_hi, in.get_buffer(), i_word, nof_symbols);
  gather_groups<8, true>(groups_lo, in.get_buffer(), i_word + 2 * nof_symbols, nof_symbols);

  // Transpose the bits of each group, so that byte k holds the bits of symbol k.
  for (uint64_t& group : groups_hi) {
    group = transpose_bits_8x8(group);
  }
  for (uint64_t& group : groups_lo) {
    group = transpose_bits_8x8(group);
  }

  unsigned nof_groups = divide_ceil(nof_symbols - i_word, 8U);
  for (unsigned i_group = 0; i_group != nof_groups; ++i_group) {
    // Groups of eight symbols start at a byte boundary of the output.
    unsigned i_symbol = i_word + 8 * i_group;
    if (nof_symbols - i_symbol >= 8) {
      interleave_group_qm10(out.get_buffer().subspan(i_symbol * Qm / 8, Qm), groups_hi[i_group], groups_lo[i_group]);
      continue;
    }

    // The last group is incomplete: only its first symbols are written.
    std::array<uint8_t, Qm> last_group;
    interleave_group_qm10(last_group, groups_hi[i_group], groups_lo[i_group]);
    ocuduvec::copy_offset(out, i_symbol * Qm, bit_buffer::from_bytes(last_group), 0, (nof_symbols - i_symbol) * Qm);
  }
}

void ldpc_rate_matcher_impl::interleave_bits(bit_buffer& out, const bit_buffer& in) const
{
  switch (modulation_order) {
    case 2:
      interleave_bits_Qm<2>(out, in);
      break;
    case 4:
      interleave_bits_Qm<4>(out, in);
      break;
    case 6:
      interleave_bits_Qm<6>(out, in);
      break;
    case 8:
      interleave_bits_Qm<8>(out, in);
      break;
    case 10:
    default:
      interleave_bits_Qm<10>(out, in);
      break;
  }
}
