// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "srs_allocator.h"
#include "srs_collision_manager.h"
#include "ocudu/adt/bounded_bitset.h"
#include "ocudu/ocudulog/logger.h"
#include "ocudu/ran/srs/srs_configuration.h"
#include "ocudu/ran/srs/srs_constants.h"
#include "ocudu/ran/tdd/tdd_ul_dl_config.h"
#include "ocudu/scheduler/sched_consts.h"

namespace ocudu {

class cell_configuration;
struct cell_resource_allocator;
class ue_cell_configuration;
struct positioning_measurement_request;

class srs_allocator_impl : public srs_allocator
{
public:
  srs_allocator_impl(const cell_configuration& cell_cfg_, srs_collision_manager& srs_col_mng_);

  aperiodic_srs_alloc_info allocate_aperiodic_srs(cell_resource_allocator&     res_alloc,
                                                  slot_point                   last_srs_slot,
                                                  const ue_cell_configuration& ue_cfg,
                                                  unsigned                     ntn_koffset) override;

private:
  // Returns the index to the SRS slot bitmap \ref srs_slots corresponding to a given slot.
  unsigned get_slot_idx(slot_point sl) const;

  // Bitmap of the TDD slot indices indicating whether a given slot can be used for aperiodic SRS allocation.
  // The TDD slot index indicates the index of a slot within the TDD period; srs_slots.test(i) returns "true" if the
  // index i corresponds to a slot that can be used for aperiodic SRS allocation, "false" otherwise.
  bounded_bitset<MAX_NOF_SLOTS_IN_TDD_PERIOD> srs_slots;

  const cell_configuration& cell_cfg;
  // Defines a time interval (since the last aperiodic SRS allocation) within which it is not possible to allocate
  // another aperiodic SRS. If not set, the SRS allocator works as no-op.
  const std::optional<unsigned> srs_prohibit_time;

  // SRS of each slot, shared with the SRS scheduler.
  srs_collision_manager& srs_col_mng;
};

} // namespace ocudu
