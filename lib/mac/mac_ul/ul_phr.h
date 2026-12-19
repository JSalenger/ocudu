// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/adt/byte_buffer.h"
#include "ocudu/adt/expected.h"
#include "ocudu/ran/logical_channel/phr_report.h"

namespace ocudu {

/// \brief Converts PH value reported by UE to dB interval based on mapping defined in Table 10.1.17.1-1 of TS 38.133.
/// \param[in] ph PH value reported by UE. This field maps to PH in table 6.1.3.8-1 of TS 38.321.
/// \return Returns the dB interval to which reported PH maps to.
inline ph_db_range ph_to_db_range(unsigned ph)
{
  static constexpr int ph_min_db_value = -32;
  static constexpr int ph_max_db_value = 38;

  if (ph == 0) {
    // PH is < -32dB.
    return {ph_min_db_value, ph_min_db_value};
  }
  if (ph == 63) {
    // PH is >= 38dB.
    return {ph_max_db_value, ph_max_db_value};
  }
  if (ph < 55) {
    return {ph_min_db_value + ph - 1, ph_min_db_value + ph};
  }
  // PH_55 (22 <= PH < 24 dB) to PH_62 (36 <= PH < 38 dB) are 2 dB wide.
  static constexpr int ph_55_min_db_value = 22;
  const int            min_db_value       = ph_55_min_db_value + 2 * (static_cast<int>(ph) - 55);
  return {min_db_value, min_db_value + 2};
}

/// \brief Converts P_CMAX,f,c value reported by UE to dBm interval based on mapping defined in Table 10.1.18.1-1 of
/// TS 38.133.
/// \param[in] p_cmax P_CMAX,f,c value reported by UE. This field maps to PH in table 6.1.3.8-2 of TS 38.321.
/// \return Returns the dBm interval to which reported P_CMAX,f,c maps to.
inline p_cmax_dbm_range p_cmax_to_dbm_range(unsigned p_cmax)
{
  static constexpr int p_cmax_min_db_value = -29;
  static constexpr int p_cmax_max_db_value = 33;

  if (p_cmax == 0) {
    // P_CMAX,f,c is < -29dBm.
    return {p_cmax_min_db_value, p_cmax_min_db_value};
  }
  if (p_cmax == 63) {
    // P_CMAX,f,c is >= 33dBm.
    return {p_cmax_max_db_value, p_cmax_max_db_value};
  }
  return {p_cmax_min_db_value + p_cmax - 1, p_cmax_min_db_value + p_cmax};
}

/// \brief Decode Single Entry PHR.
/// \remark See TS 38.321, 6.1.3.8.
inline phr_report decode_se_phr(byte_buffer_view payload)
{
  ocudu_sanity_check(not payload.empty(), "Trying to decode SE-PHR but payload is empty.");
  ocudu_sanity_check(payload.length() == 2, "Invalid payload length={} while decoding SE-PHR.", payload.length());
  phr_report se_phr = {};
  se_phr.set_se_phr(cell_ph_report{.serv_cell_id = SERVING_PCELL_IDX,
                                   .ph_type      = ph_field_type_t::type1,
                                   .ph           = ph_to_db_range(payload[0] & 0b00111111U),
                                   .p_cmax       = p_cmax_to_dbm_range(payload[1] & 0b00111111U)});
  return se_phr;
}

/// \brief Decode Multiple Entry PHR.
///
/// The payload layout is (TS 38.321, 6.1.3.9):
///  - Ci bitmap of 1 octet (C7..C1, R) or 4 octets (C31..C24 ... C7..C1, R). Ci=1 means that the PH of the SCell with
///    ServCellIndex i is reported. The PCell is always reported.
///  - Optionally, the Type 2 PH of the SpCell of the other MAC entity (only if the UE is configured with
///    phr-ModeOtherCG=real), which is not associated with any cell of this cell group and is skipped.
///  - The PH of the PCell, followed by the PH of every SCell flagged in the bitmap, in ascending ServCellIndex order.
///    Each is an octet "P|V|PH", followed, only when V=0 (real transmission), by an octet "R|R|P_CMAX,f,c".
///
/// \remark The PH type of each cell cannot be inferred from the MAC CE alone. All cells are reported as Type 1, which
/// is the type reported for cells with a real PUSCH transmission. Entries with V=1 (reference format) carry no
/// P_CMAX,f,c and are returned with an empty \c p_cmax.
/// \param[in] payload MAC CE payload, without subheader.
/// \param[in] four_octet_bitmap Whether the Ci bitmap has 4 octets (LCID 54) or 1 octet (LCID 56).
/// \param[in] other_cg_type2_present Whether the Type 2 PH of the other MAC entity is present.
/// \return The PHR, or an error message if the payload is malformed.
inline expected<phr_report, std::string>
decode_me_phr(byte_buffer_view payload, bool four_octet_bitmap, bool other_cg_type2_present = false)
{
  const size_t bitmap_len = four_octet_bitmap ? 4 : 1;
  if (payload.length() < bitmap_len + 1) {
    return make_unexpected(fmt::format("ME-PHR payload too short ({} bytes)", payload.length()));
  }

  // Cells reported, in ascending ServCellIndex order. The PCell is always reported.
  static_vector<serv_cell_index_t, MAX_NOF_SERVING_CELLS> cells;
  cells.push_back(SERVING_PCELL_IDX);
  for (unsigned i = 1; i != 8 * bitmap_len; ++i) {
    if ((payload[i / 8] >> (i % 8)) & 1U) {
      cells.push_back(static_cast<serv_cell_index_t>(i));
    }
  }

  size_t pos = bitmap_len;
  // Reads one "P|V|PH" octet and, if V=0, the "R|R|P_CMAX" octet. Returns false if the payload is too short.
  auto read_entry = [&](unsigned& ph, std::optional<unsigned>& p_cmax) {
    if (pos >= payload.length()) {
      return false;
    }
    const uint8_t ph_octet = payload[pos++];
    ph                     = ph_octet & 0b00111111U;
    const bool virtual_ph  = (ph_octet & 0b01000000U) != 0;
    p_cmax.reset();
    if (not virtual_ph) {
      if (pos >= payload.length()) {
        return false;
      }
      p_cmax = payload[pos++] & 0b00111111U;
    }
    return true;
  };

  unsigned                ph = 0;
  std::optional<unsigned> p_cmax;
  if (other_cg_type2_present and not read_entry(ph, p_cmax)) {
    return make_unexpected(std::string{"ME-PHR truncated in Type 2 PH of the other MAC entity"});
  }

  static_vector<cell_ph_report, MAX_NOF_DU_CELLS> reports;
  for (serv_cell_index_t cell : cells) {
    if (not read_entry(ph, p_cmax)) {
      return make_unexpected(fmt::format("ME-PHR truncated in PH of serv_cell_id={}", fmt::underlying(cell)));
    }
    if (reports.full()) {
      return make_unexpected(std::string{"ME-PHR reports more cells than supported"});
    }
    cell_ph_report rep{.serv_cell_id = cell, .ph_type = ph_field_type_t::type1, .ph = ph_to_db_range(ph)};
    if (p_cmax.has_value()) {
      rep.p_cmax = p_cmax_to_dbm_range(*p_cmax);
    }
    reports.push_back(rep);
  }
  if (pos != payload.length()) {
    return make_unexpected(fmt::format("ME-PHR has {} unexpected trailing bytes", payload.length() - pos));
  }

  phr_report phr = {};
  phr.set_me_phr(reports);
  return phr;
}

} // namespace ocudu
