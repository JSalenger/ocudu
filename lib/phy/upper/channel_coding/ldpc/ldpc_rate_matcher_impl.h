// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief LDPC rate matcher declaration.

#pragma once

#include "ldpc_graph_impl.h"
#include "ocudu/phy/upper/channel_coding/ldpc/ldpc_encoder_buffer.h"
#include "ocudu/phy/upper/channel_coding/ldpc/ldpc_rate_matcher.h"

namespace ocudu {

/// \brief Generic LDPC rate matching implementation, as per TS38.212 Section 5.4.2.
///
/// It selects the bits from the packed encoder buffer and interleaves them packed, with portable 8x8 bit matrix
/// transpositions.
class ldpc_rate_matcher_impl : public ldpc_rate_matcher
{
public:
  // See interface for the documentation.
  void rate_match(bit_buffer& output, const ldpc_encoder_buffer& input, const codeblock_metadata& cfg) override;

protected:
  /// \brief Padding of the packed buffer, in bits, for the reads past the last selected bit.
  ///
  /// The packed interleavers read up to one block of 256 bits plus one 256-bit word past the last bit.
  static constexpr unsigned packed_buffer_padding = 512;

  /// \brief Carries out bit interleaving on packed bits, as per TS38.212 Section 5.4.2.2.
  ///
  /// \param[out] out Sequence of interleaved bits.
  /// \param[in]  in  Sequence of selected bits, followed by \ref packed_buffer_padding bits of padding.
  virtual void interleave_bits(bit_buffer& out, const bit_buffer& in) const;

  /// \brief Carries out bit interleaving on packed bits with portable code, from a given symbol.
  ///
  /// \param[out] out            Sequence of interleaved bits.
  /// \param[in]  in             Sequence of selected bits, followed by \ref packed_buffer_padding bits of padding.
  /// \param[in]  i_first_symbol First symbol to interleave, a multiple of eight. The previous ones are not written.
  void interleave_bits_generic(bit_buffer& out, const bit_buffer& in, unsigned i_first_symbol) const;

  /// Modulation order.
  unsigned modulation_order = 1;

private:
  /// Initializes the rate matcher internal state.
  void init(const codeblock_metadata& cfg, unsigned block_length, unsigned rm_length);

  /// \brief Carries out bit selection on packed bits, as per TS38.212 Section 5.4.2.1.
  ///
  /// \param[out] out Sequence of selected bits, with the rate-matched length.
  /// \param[in]  in  Input encoded codeblock.
  void select_bits_packed(bit_buffer& out, const ldpc_encoder_buffer& in) const;

  /// Packed sequence of selected bits.
  static_bit_buffer<ldpc::MAX_CODEBLOCK_RM_SIZE + packed_buffer_padding> packed_buffer;
  /// Redundancy version, values in {0, 1, 2, 3}.
  unsigned rv = 0;
  /// Base graph.
  ldpc_base_graph_type base_graph = ldpc_base_graph_type::BG1;
  /// Number of systematic bits (including filler bits) in the codeblock.
  unsigned nof_systematic_bits = 0;
  /// Number of filler bits.
  unsigned nof_filler_bits = 0;
  /// Buffer length.
  unsigned buffer_length = 0;
  /// Shift \f$ k_0 \f$ as defined in TS38.212 Table 5.4.2.1-2
  unsigned shift_k0 = 0;
};

} // namespace ocudu
