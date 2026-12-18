// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "srs_collision_manager.h"
#include "ocudu/scheduler/resource_grid_util.h"

using namespace ocudu;

srs_collision_manager::srs_collision_manager(const cell_configuration& cell_cfg) :
  slots(get_allocator_ring_size_gt_min(get_max_slot_ul_alloc_delay(cell_cfg.ntn_ul_alloc_delay_slots()) + 1),
        slot_context{cell_res_bitmap(MAX_NOF_DU_UES),
                     cell_slot_resource_grid(cell_cfg.params.ul_cfg_common.freq_info_ul.scs_carrier_list)})
{
}

void srs_collision_manager::slot_indication(slot_point sl_tx)
{
  slot_context& ctx = slots[(sl_tx - 1).count()];
  ctx.used_cell_res.reset();
  ctx.srs_grid.clear();
}

void srs_collision_manager::stop()
{
  for (slot_context& ctx : slots) {
    ctx.used_cell_res.reset();
    ctx.srs_grid.clear();
  }
}

bool srs_collision_manager::can_allocate(const cell_slot_resource_allocator& slot_alloc,
                                         std::optional<unsigned>             cell_res_id,
                                         const grant_info&                   grant) const
{
  const slot_context& ctx = slots[slot_alloc.slot.count()];
  if (cell_res_id.has_value()) {
    ocudu_assert(*cell_res_id < ctx.used_cell_res.size(),
                 "Cell resource ID {} exceeds the bitset size {}",
                 *cell_res_id,
                 ctx.used_cell_res.size());
    if (ctx.used_cell_res.test(*cell_res_id)) {
      return false;
    }
  }
  // The RBs of the other SRS of the slot are ignored, so that only the other grants count as a collision.
  return not slot_alloc.ul_res_grid.collides(grant, &ctx.srs_grid);
}

const srs_info* srs_collision_manager::allocate(cell_slot_resource_allocator& slot_alloc,
                                                const srs_info&               pdu,
                                                const grant_info&             grant,
                                                std::optional<unsigned>       cell_res_id)
{
  const srs_info* new_pdu = slot_alloc.result_builder().ul().srss().emplace_back(pdu);
  if (new_pdu == nullptr) {
    return nullptr;
  }

  slot_context& ctx = slots[slot_alloc.slot.count()];
  if (cell_res_id.has_value()) {
    ocudu_assert(*cell_res_id < ctx.used_cell_res.size(),
                 "Cell resource ID {} exceeds the bitset size {}",
                 *cell_res_id,
                 ctx.used_cell_res.size());
    ctx.used_cell_res.set(*cell_res_id);
  }
  ctx.srs_grid.fill(grant);
  slot_alloc.ul_res_grid.fill(grant);
  return new_pdu;
}
