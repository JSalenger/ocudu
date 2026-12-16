// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/adt/static_vector.h"
#include "ocudu/ran/beamforming/beam_identifier.h"
#include "ocudu/ran/precoding/precoding_codebook_type2_helpers.h"
#include <cstdint>
#include <variant>

namespace ocudu {
namespace fapi {

/// Index of a precoding matrix in the precoding matrix table, as per SCF-222 v10.0 section 3.4.2.5, in table Tx
/// precoding and beamforming PDU.
using precoding_matrix_index = uint16_t;

/// \brief Precoding weights of a Physical Resource Group (PRG), as per SCF-222 v10.0 section 3.4.2.8.
///
/// The number of weights is the number of transmit antennas times the number of layers. The Type II codebook is
/// the only codebook that signals them, so the weights hold its two layers. A codebook of a later release that
/// signals the weights for more layers widens this type, and leaves the Type II one untouched.
using prg_precoding_weights = typeII_precoding_weight_matrix;

/// \brief Precoding and beamforming PDU.
///
/// The alternative held by \ref scheme selects the SCF-222 v10.0 transmission scheme (trp-Scheme), which has no field
/// of its own:
/// - \c std::monostate for trp-Scheme 0 without precoding nor beamforming (precodingInUse = 0, dig-BF-Interfaces = 0);
/// - \ref semi_static_precoding for trp-Scheme 0 (section 3.4.2.5) with precoding, beamforming or both; and
/// - \ref dynamic_precoding for trp-Scheme 6 (section 3.4.2.8).
///
/// Every group size is in resource blocks, and the groups are anchored at CRB 0, as the 3GPP PRGs of TS 38.214
/// Section 5.1.2.3. A size of zero selects a single wideband group that spans the complete allocation.
struct tx_precoding_and_beamforming_pdu {
  /// \brief Semi-static precoding and beamforming, as per SCF-222 v10.0 section 3.4.2.5, in table Tx precoding and
  /// beamforming PDU.
  ///
  /// The precoding and the beams are indices into the precoding matrix table and the digital beam table that are
  /// configured at cell setup. Each Precoding Matrix Resource Group (PMRG) lies within a single Beamforming Group
  /// (BFG), and the transmission of a PMRG uses its precoding matrix and then the beams of its BFG.
  ///
  /// It carries at least one PMRG or one BFG. Without either, the PDU holds \c std::monostate instead.
  struct semi_static_precoding {
    /// [Implementation-defined] A single BFG suffices, because the beams derive from the wideband PMI parameters i_1.
    static constexpr unsigned max_nof_bfgs = 1;
    /// [Implementation-defined] A single PMRG, as subband PMI, whose parameters i_2 vary per PMRG, is not supported.
    static constexpr unsigned max_nof_pmrgs = 1;

    /// \brief BFG size in resource blocks.
    ///
    /// Zero selects a wideband BFG. Otherwise, it is a multiple of \ref pmrg_size.
    uint16_t bfg_size = 0;
    /// \brief Beams of each BFG.
    ///
    /// Each list holds the beam that carries each port of the precoding matrix, and all lists have the same size, which
    /// is the number of digital beamforming interfaces (dig-BF-Interfaces). An empty \c bfgs selects the antenna ports,
    /// that is, no beamforming (dig-BF-Interfaces = 0). A BFG with an empty list is invalid.
    static_vector<precoding_beam_list, max_nof_bfgs> bfgs;
    /// \brief PMRG size in resource blocks.
    ///
    /// Zero selects a wideband PMRG, which requires a wideband BFG.
    uint16_t pmrg_size = 0;
    /// \brief Precoding matrix of each PMRG, as an index into the precoding matrix table.
    ///
    /// An empty \c pmrgs selects the identity precoding, which maps each layer onto the port with the same index
    /// (precodingInUse = 0).
    static_vector<precoding_matrix_index, max_nof_pmrgs> pmrgs;
  };

  /// \brief Dynamic precoding with explicit weights signalled per PDU, as per SCF-222 v10.0 section 3.4.2.8, in table
  /// Tx Precoding based on dynamic weight signalling by L2/L3.
  ///
  /// It carries the precodings that the precoding matrix table cannot hold, as the table only holds the matrices that
  /// are enumerable at cell creation, which excludes the Type II codebook ones. The weights span every transmit
  /// antenna, so there is no beamforming stage.
  ///
  /// [Implementation-defined] A single MU-MIMO group and a single wideband PRG are supported.
  struct dynamic_precoding {
    /// PRG size in resource blocks. Zero selects a wideband PRG.
    uint16_t prg_size = 0;
    /// Precoding weights of the PRG.
    prg_precoding_weights weights;
  };

  /// \brief Precoding and beamforming scheme.
  ///
  /// [Implementation-defined] \c std::monostate, the default, selects no precoding and no beamforming, that is, each
  /// layer is mapped onto the antenna port with the same index.
  std::variant<std::monostate, semi_static_precoding, dynamic_precoding> scheme;
};

} // namespace fapi
} // namespace ocudu
