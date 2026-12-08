// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "ldpc_rate_matcher_avx2.h"
#include "ldpc_rate_matcher_avx2_helpers.h"
#include "ocudu/ocuduvec/bit.h"
#include "ocudu/ran/sch/modulation_scheme.h"
#include <array>
#include <cstring>

using namespace ocudu;

namespace {

/// Number of symbols interleaved at a time.
constexpr unsigned BATCH_SIZE = 32;

/// \brief Positions of the rows of the selected bits, as per TS38.212 Section 5.4.2.2.
///
/// Row \c j starts at the bit <tt>j * K</tt> of the selected bits, where \c K is the number of symbols. Since the
/// batches start at a byte boundary of the rows, the positions are the same for all the batches.
///
/// The 32 bits of a row read by a batch are within the two overlapping 32-bit words that start at the bytes
/// \c bytes[j] and <tt>bytes[j] + 1</tt> of the batch. Byte \c b of the 32-bit lane \c L of a segment tests the bit of
/// symbol <tt>8 * b + L</tt>, which is in either word depending on the position \c bits[j] of the row within its byte.
struct interleaving_offsets {
  /// Byte that holds the first bit of each row.
  std::array<std::size_t, MODULATION_MAX_BITS_PER_SYMBOL> bytes;
  /// Bits of the first word tested by each byte of a segment, for each row.
  __m256i first_word_masks[MODULATION_MAX_BITS_PER_SYMBOL];
  /// Bits of the second word tested by each byte of a segment, for each row.
  __m256i second_word_masks[MODULATION_MAX_BITS_PER_SYMBOL];
};

/// Segment masks for each position of the first bit of a row within its byte.
struct segment_masks_table {
  /// Masks of the first word, indexed by the bit position and by the 32-bit lane.
  alignas(32) std::array<std::array<uint32_t, 8>, 8> first_word;
  /// Masks of the second word, indexed by the bit position and by the 32-bit lane.
  alignas(32) std::array<std::array<uint32_t, 8>, 8> second_word;
};

} // namespace

static constexpr segment_masks_table make_segment_masks_table()
{
  segment_masks_table table = {};
  for (unsigned bit_offset = 0; bit_offset != 8; ++bit_offset) {
    for (unsigned lane = 0; lane != 8; ++lane) {
      // Lane L tests the bit L + bit_offset of the bytes of the row, counting from the most significant bit. Past the
      // eighth bit, the bit is in the next byte, that is, in the second word.
      unsigned bit = lane + bit_offset;

      table.first_word[bit_offset][lane]  = (bit < 8) ? 0x01010101U * (0x80U >> bit) : 0;
      table.second_word[bit_offset][lane] = (bit < 8) ? 0 : 0x01010101U * (0x80U >> (bit - 8));
    }
  }
  return table;
}

static constexpr segment_masks_table segment_masks = make_segment_masks_table();

/// \brief Calculates the positions of the rows of the selected bits.
///
/// \tparam    Qm          Modulation order, that is, the number of rows. The positions of the other rows are not set.
/// \param[in] nof_symbols Number of symbols \c K.
template <unsigned Qm>
static interleaving_offsets calc_offsets(unsigned nof_symbols)
{
  interleaving_offsets offsets;
  for (unsigned j = 0; j != Qm; ++j) {
    unsigned first_bit = j * nof_symbols;
    unsigned bit       = first_bit % 8;

    offsets.bytes[j] = first_bit / 8;
    offsets.first_word_masks[j] =
        _mm256_load_si256(reinterpret_cast<const __m256i*>(segment_masks.first_word[bit].data()));
    offsets.second_word_masks[j] =
        _mm256_load_si256(reinterpret_cast<const __m256i*>(segment_masks.second_word[bit].data()));
  }
  return offsets;
}

/// \brief Reads the 32 bits of a row for a batch, one bit per byte, in lane order.
///
/// The words are broadcast from memory, so no scalar instruction is needed per row.
///
/// \param[in] data            Selected bits, most significant bit first, with padding.
/// \param[in] byte_offset_all First byte of the batch within the rows.
/// \param[in] offsets         Positions of the rows.
/// \param[in] row             Row to read.
/// \param[in] seg             Bit of the symbols that takes the row bits, counting from the least significant bit.
/// \return Byte \c b of the 32-bit lane \c L holds the bit of symbol <tt>8 * b + L</tt> of the batch in the bit \c seg.
/// \remark The five bytes starting at the first byte of the 32 bits must be within \c data.
static __m256i interleave_segment(span<const uint8_t>         data,
                                  std::size_t                 byte_offset_all,
                                  const interleaving_offsets& offsets,
                                  unsigned                    row,
                                  unsigned                    seg)
{
  // The 64-bit offsets let the compiler fold the address of each row into the broadcast instructions.
  std::size_t byte = byte_offset_all + offsets.bytes[row];
  int32_t     first_word;
  int32_t     second_word;
  std::memcpy(&first_word, data.subspan(byte, sizeof(first_word)).data(), sizeof(first_word));
  std::memcpy(&second_word, data.subspan(byte + 1, sizeof(second_word)).data(), sizeof(second_word));

  __m256i vec = _mm256_or_si256(_mm256_and_si256(_mm256_set1_epi32(first_word), offsets.first_word_masks[row]),
                                _mm256_and_si256(_mm256_set1_epi32(second_word), offsets.second_word_masks[row]));
  vec         = _mm256_min_epu8(vec, _mm256_set1_epi8(1));
  return _mm256_slli_epi32(vec, seg);
}

/// \brief Reorders the 32 bytes of a batch from lane order to symbol order.
///
/// \param[in] vec Bytes in the order of interleave_segment().
/// \return Byte \c k holds the byte of symbol \c k.
static __m256i shuffle_8x32(__m256i vec)
{
  // Transpose each 128-bit half as a 4x4 byte matrix, so that 32-bit word i of half h holds symbols 8 * i + 4 * h to
  // 8 * i + 4 * h + 3. Then, sort the words.
  // clang-format off
  const __m256i perm_byte = _mm256_setr_epi8(0, 4, 8, 12, 1, 5, 9, 13, 2, 6, 10, 14, 3, 7, 11, 15,
                                             0, 4, 8, 12, 1, 5, 9, 13, 2, 6, 10, 14, 3, 7, 11, 15);
  // clang-format on
  vec = _mm256_shuffle_epi8(vec, perm_byte);
  return _mm256_permutevar8x32_epi32(vec, _mm256_setr_epi32(0, 4, 1, 5, 2, 6, 3, 7));
}

/// \brief Concatenates the bits of the 32 symbols of a batch, one symbol per byte.
///
/// \param[in] data            Selected bits, most significant bit first, with padding.
/// \param[in] byte_offset_all First byte of the batch within the rows.
/// \param[in] offsets         Positions of the rows.
/// \param[in] first_row       First row to concatenate, which takes the most significant bit of the symbols.
/// \param[in] nof_rows        Number of rows to concatenate.
/// \return Byte \c k holds the bits of symbol \c k of the batch in the rows, the first one in the most significant
/// position.
static __m256i concatenate_segments(span<const uint8_t>         data,
                                    std::size_t                 byte_offset_all,
                                    const interleaving_offsets& offsets,
                                    unsigned                    first_row,
                                    unsigned                    nof_rows)
{
  // Each row takes its own bit, so the rows are independent of each other. The byte order of the rows is the same,
  // so the symbols are reordered once.
  __m256i vec = _mm256_setzero_si256();
  for (unsigned seg = 0; seg != nof_rows; ++seg) {
    unsigned row = first_row + nof_rows - 1 - seg;
    vec          = _mm256_or_si256(vec, interleave_segment(data, byte_offset_all, offsets, row, seg));
  }
  return shuffle_8x32(vec);
}

/// \brief Packs the 32 symbols of a batch into <tt>4 * Qm</tt> bytes, most significant bit first.
///
/// \param[out] output Destination of the <tt>4 * Qm</tt> bytes.
/// \param[in]  vec    Symbols, one per byte, in their \c Qm least significant bits.
/// \remark Only the modulation orders up to eight are specialized.
template <unsigned Qm>
static void pack_avx2(span<uint8_t> output, __m256i vec);

template <>
void pack_avx2<2>(span<uint8_t> output, __m256i vec)
{
  // Merge symbol pairs into 4 bits, then pairs of pairs into bytes.
  vec = _mm256_maddubs_epi16(vec, _mm256_set1_epi16(0x0104));
  vec = _mm256_madd_epi16(vec, _mm256_set1_epi32(0x00010010));

  // Take the least significant byte of each 32-bit word, four bytes per 128-bit lane.
  // clang-format off
  const __m256i byte_shuffle = _mm256_setr_epi8(0, 4, 8, 12, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
                                                0, 4, 8, 12, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1);
  // clang-format on
  vec = _mm256_shuffle_epi8(vec, byte_shuffle);

  // Join the first 32-bit word of each 128-bit lane.
  vec = _mm256_permutevar8x32_epi32(vec, _mm256_setr_epi32(0, 4, 0, 0, 0, 0, 0, 0));
  _mm_storel_epi64(reinterpret_cast<__m128i*>(output.first(8).data()), _mm256_castsi256_si128(vec));
}

template <>
void pack_avx2<4>(span<uint8_t> output, __m256i vec)
{
  // Merge symbol pairs into bytes.
  vec = _mm256_maddubs_epi16(vec, _mm256_set1_epi16(0x0110));
  vec = _mm256_packus_epi16(vec, vec);
  vec = _mm256_permute4x64_epi64(vec, _MM_SHUFFLE(3, 1, 2, 0));
  _mm_storeu_si128(reinterpret_cast<__m128i*>(output.first(16).data()), _mm256_castsi256_si128(vec));
}

template <>
void pack_avx2<6>(span<uint8_t> output, __m256i vec)
{
  // Merge symbol pairs into 12 bits, then pairs of pairs into 24 bits.
  vec = _mm256_maddubs_epi16(vec, _mm256_set1_epi16(0x0140));
  vec = _mm256_madd_epi16(vec, _mm256_set1_epi32(0x00011000));

  // Write the three bytes of each 24-bit word in big-endian order, twelve bytes per 128-bit lane.
  // clang-format off
  const __m256i be_shuffle = _mm256_setr_epi8(2, 1, 0, 6, 5, 4, 10, 9, 8, 14, 13, 12, -1, -1, -1, -1,
                                              2, 1, 0, 6, 5, 4, 10, 9, 8, 14, 13, 12, -1, -1, -1, -1);
  // clang-format on
  vec = _mm256_shuffle_epi8(vec, be_shuffle);

  // Join the 24 bytes, so that two stores write them and nothing past them.
  vec = _mm256_permutevar8x32_epi32(vec, _mm256_setr_epi32(0, 1, 2, 4, 5, 6, 0, 0));
  _mm_storeu_si128(reinterpret_cast<__m128i*>(output.subspan(0, 16).data()), _mm256_castsi256_si128(vec));
  _mm_storel_epi64(reinterpret_cast<__m128i*>(output.subspan(16, 8).data()), _mm256_extracti128_si256(vec, 1));
}

template <>
void pack_avx2<8>(span<uint8_t> output, __m256i vec)
{
  // Each symbol is a byte.
  _mm256_storeu_si256(reinterpret_cast<__m256i*>(output.first(32).data()), vec);
}

/// \brief Interleaves a batch of 32 symbols, as per TS38.212 Section 5.4.2.2.
///
/// \param[out] output          Destination of the <tt>4 * Qm</tt> bytes of the interleaved symbols.
/// \param[in]  data            Selected bits, most significant bit first, with padding.
/// \param[in]  byte_offset_all First byte of the batch within the rows.
/// \param[in]  offsets         Positions of the \c Qm rows.
template <unsigned Qm>
static __always_inline void interleave_batch_qm(span<uint8_t>               output,
                                span<const uint8_t>         data,
                                std::size_t                 byte_offset_all,
                                const interleaving_offsets& offsets)
{
  if constexpr (Qm == 10) {
    // The two most significant bits and the eight least significant bits of each symbol, in separate bytes.
    ldpc_rm_avx2::pack_qm10_x32(output,
                                concatenate_segments(data, byte_offset_all, offsets, 0, 2),
                                concatenate_segments(data, byte_offset_all, offsets, 2, 8));
  } else {
    pack_avx2<Qm>(output, concatenate_segments(data, byte_offset_all, offsets, 0, Qm));
  }
}

/// \brief Interleaves the symbols in batches of 32, as per TS38.212 Section 5.4.2.2.
///
/// \param[out] out  Interleaved bits, most significant bit first. Its size is <tt>Qm * K</tt>, where \c K is the
///                  number of symbols.
/// \param[in]  data Selected bits, most significant bit first, with padding. Bit \c j of symbol \c i is the bit
///                  <tt>j * K + i</tt> of \c data.
template <unsigned Qm>
static void interleave_bits_qm(bit_buffer& out, span<const uint8_t> data)
{
  // Each batch of 32 symbols fills 4 * Qm bytes.
  static constexpr unsigned num_bytes_per_batch = Qm * BATCH_SIZE / 8;

  unsigned                   nof_symbols = out.size() / Qm;
  span<uint8_t>              out_bytes   = out.get_buffer();
  const interleaving_offsets offsets     = calc_offsets<Qm>(nof_symbols);

  unsigned nof_batches = nof_symbols / BATCH_SIZE;
  for (unsigned j = 0; j != nof_batches; ++j) {
    interleave_batch_qm<Qm>(out_bytes.subspan(j * num_bytes_per_batch, num_bytes_per_batch),
                            data,
                            std::size_t(j) * BATCH_SIZE / 8,
                            offsets);
  }

  // The symbols that do not fill a batch are interleaved as a whole batch into a temporary buffer. The reads past the
  // end of the rows are within the padding and only affect the symbols that are not copied.
  unsigned nof_last_symbols = nof_symbols % BATCH_SIZE;
  if (nof_last_symbols != 0) {
    std::array<uint8_t, num_bytes_per_batch> last_batch;
    interleave_batch_qm<Qm>(last_batch, data, std::size_t(nof_batches) * BATCH_SIZE / 8, offsets);
    ocuduvec::copy_offset(
        out, nof_batches * BATCH_SIZE * Qm, bit_buffer::from_bytes(last_batch), 0, nof_last_symbols * Qm);
  }
}

void ldpc_rate_matcher_avx2::interleave_bits(bit_buffer& out, const bit_buffer& in) const
{
  span<const uint8_t> in_bytes = in.get_buffer();
  switch (modulation_order) {
    case 2:
      interleave_bits_qm<2>(out, in_bytes);
      break;
    case 4:
      interleave_bits_qm<4>(out, in_bytes);
      break;
    case 6:
      interleave_bits_qm<6>(out, in_bytes);
      break;
    case 8:
      interleave_bits_qm<8>(out, in_bytes);
      break;
    case 10:
    default:
      interleave_bits_qm<10>(out, in_bytes);
      break;
  }
}
