// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "../cell/resource_grid.h"
#include "ocudu/adt/bounded_bitset.h"
#include "ocudu/adt/circular_vector.h"
#include "ocudu/ran/du_types.h"
#include "ocudu/scheduler/result/srs_info.h"
#include <optional>

namespace ocudu {

class cell_configuration;

/// \brief Keeps track of the SRS allocated in each slot of the resource grid, for the SRS scheduler and allocator.
///
/// The SRS of several UEs can share RBs and symbols, as they differ by comb offset, cyclic shift or sequence ID, while
/// the UL resource grid only says whether an RB is used. The manager keeps the RBs and symbols of the SRS of each slot
/// apart from the other grants, so that an SRS check can ignore the other SRS and still detect the other grants.
/// This holds only if no SRS of the grid overlaps another grant, thus each SRS passes \c can_allocate before it is
/// allocated.
class srs_collision_manager
{
public:
  explicit srs_collision_manager(const cell_configuration& cell_cfg);

  /// Clears the SRS of the slot that leaves the resource grid, which is the slot before \c sl_tx.
  void slot_indication(slot_point sl_tx);

  /// Clears the SRS of all the slots, on cell deactivation.
  void stop();

  /// \brief Checks whether an SRS can use a cell SRS resource and a set of RBs and symbols in a slot.
  /// \param[in] slot_alloc slot of the SRS.
  /// \param[in] cell_res_id cell SRS resource of the SRS. It has no value for the SRS of UEs of other cells, whose
  /// resources belong to the other cells.
  /// \param[in] grant RBs and symbols of the SRS.
  /// \return false if another SRS of the slot uses the cell SRS resource, or if a grant other than an SRS uses some of
  /// the RBs and symbols.
  [[nodiscard]] bool can_allocate(const cell_slot_resource_allocator& slot_alloc,
                                  std::optional<unsigned>             cell_res_id,
                                  const grant_info&                   grant) const;

  /// \brief Adds an SRS PDU to the results of a slot, and reserves its RBs and symbols in the UL resource grid.
  /// \param[in,out] slot_alloc slot of the SRS.
  /// \param[in] pdu SRS PDU.
  /// \param[in] grant RBs and symbols of the SRS.
  /// \param[in] cell_res_id cell SRS resource of the SRS. It has no value for the SRS of UEs of other cells, whose
  /// resources belong to the other cells.
  /// \return the PDU added to the results, or nullptr if the SRS PDU list of the slot is full.
  const srs_info* allocate(cell_slot_resource_allocator& slot_alloc,
                           const srs_info&               pdu,
                           const grant_info&             grant,
                           std::optional<unsigned>       cell_res_id);

private:
  // Bitset indexed by cell SRS resource ID, whose range is the number of SRS resources generated for the cell.
  // Note: It cannot be bounded by the number of UEs of a cell, as the generated resources are tied to a slot offset and
  // a symbol interval, and dropping the excess ones would prevent the allocator from spreading the SRS.
  using cell_res_bitmap = bounded_bitset<MAX_NOF_DU_UES>;

  struct slot_context {
    // Cell SRS resources used in the slot.
    cell_res_bitmap used_cell_res;
    // RBs and symbols of the SRS of the slot.
    cell_slot_resource_grid srs_grid;
  };

  // Ring of SRS slot contexts indexed by slot.
  circular_vector<slot_context> slots;
};

} // namespace ocudu
