// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "srs_allocator_impl.h"
#include "../cell/resource_grid.h"
#include "../config/ue_configuration.h"
#include "../rrm/srs_resource_manager_helpers.h"
#include "srs_helpers.h"

using namespace ocudu;

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

srs_allocator_impl::srs_allocator_impl(const cell_configuration& cell_cfg_) :
  cell_cfg(cell_cfg_),
  srs_prohibit_time(cell_cfg_.aperiodic_srs_prohibit_time.has_value()
                        ? std::optional<unsigned>(static_cast<unsigned>(*cell_cfg_.aperiodic_srs_prohibit_time))
                        : std::nullopt),
  srs_allocation_ring(
      get_allocator_ring_size_gt_min(get_max_slot_ul_alloc_delay(cell_cfg_.ntn_ul_alloc_delay_slots()) + 1),
      slot_srs_allocation(MAX_NOF_DU_UES))
{
  for (auto& srs_slot_alloc : srs_allocation_ring) {
    srs_slot_alloc.reset();
  }

  if (not cell_cfg.is_tdd()) {
    // With FDD, we consider all the slots can be used for aperiodic SRS; we only use one entry in the bitset.
    srs_slots.resize(1U);
    constexpr unsigned only_fdd_slot_idx = 0U;
    srs_slots.set(only_fdd_slot_idx);
  } else {
    // TODO: read the SRS slots from the cell configuration, once the RRM passes them to the scheduler.
    srs_slots = srs_res_mng_details::get_aperiodic_srs_slots(*cell_cfg.params.tdd_cfg);
  }
}

/////////////////////          Public functions        ////////////////////////////

void srs_allocator_impl::slot_indication(slot_point slot_tx)
{
  if (not srs_prohibit_time.has_value()) {
    return;
  }

  // If last_sl_ind is not valid (not initialized), then the check sl_tx == last_sl_ind + 1 does not matter.
  ocudu_sanity_check(not last_sl_ind.valid() or slot_tx == last_sl_ind + 1, "Detected a skipped slot");

  // Update Slot.
  last_sl_ind = slot_tx;

  // Clear previous slot SRS usage.
  srs_allocation_ring[(slot_tx - 1).count()].reset();
}

aperiodic_srs_alloc_info srs_allocator_impl::allocate_aperiodic_srs(cell_resource_allocator&     res_alloc,
                                                                    slot_point                   last_srs_slot,
                                                                    const ue_cell_configuration& ue_cfg,
                                                                    unsigned                     ntn_koffset)
{
  if (not srs_prohibit_time.has_value()) {
    return {};
  }

  const srs_config& srs_cfg     = ue_cfg.init_bwp().ul.ded()->srs_cfg.value();
  const slot_point  pdcch_slot  = res_alloc[0].slot;
  const auto&       srs_res     = srs_cfg.srs_res_list.front();
  const auto&       srs_set     = srs_cfg.srs_res_set_list.front();
  const auto& aperiodic_srs_set = std::get<srs_config::srs_resource_set::aperiodic_resource_type>(srs_set.res_type);
  // NOTE: the presence of the optional slot_offset must have been validated at the moment the cfg is created.
  const unsigned   sl_offset          = aperiodic_srs_set.slot_offset.value();
  const slot_point candidate_srs_slot = pdcch_slot + cell_cfg.ul_delay(sl_offset + ntn_koffset);
  const unsigned   srs_slot_idx       = get_slot_idx(candidate_srs_slot);
  ocudu_assert(srs_slot_idx < srs_slots.size(), "SRS slot index");

  // Check if the SRS can be allocated in the candidate slot.
  if (not srs_slots.test(srs_slot_idx)) {
    return {};
  }

  // We can't transmit if candidate_srs_slot is inside the prohibit window.
  if (last_srs_slot.valid() and candidate_srs_slot < last_srs_slot + srs_prohibit_time.value()) {
    return {};
  }

  auto& srs_slot_res_alloc = res_alloc[cell_cfg.ul_delay(sl_offset + ntn_koffset)];
  // The UEs of the cell leave MAX_SRS_POS_PDUS_PER_SLOT SRS PDUs of the slot to the positioning measurements of UEs of
  // other cells, which have no C-RNTI.
  const span<const srs_info> slot_srss  = srs_slot_res_alloc.result_reader().ul().srss();
  const auto                 nof_ue_srs = static_cast<unsigned>(
      std::count_if(slot_srss.begin(), slot_srss.end(), [](const srs_info& pdu) { return is_crnti(pdu.crnti); }));
  if (srs_slot_res_alloc.result_builder().ul().srss().full() or nof_ue_srs >= MAX_UE_SRS_PDUS_PER_SLOT) {
    return {};
  }

  if (not alloc_srs_resource(candidate_srs_slot, srs_res.id.cell_res_id)) {
    return {};
  }

  // At this point, the SRS allocation has been successful, we proceed with adding the results (SRS PDU and marking the
  // resource grid).
  // Note: t_srs_period, t_offset and positioning_report_requested do not apply to aperiodic SRS.
  const bwp_configuration&         ul_bwp_cfg = cell_cfg.params.ul_cfg_common.init_ul_bwp.generic_params;
  [[maybe_unused]] const srs_info* pdu =
      srs_slot_res_alloc.result_builder().ul().srss().emplace_back(make_srs_pdu(ue_cfg.crnti, ul_bwp_cfg, srs_res));
  ocudu_assert(pdu != nullptr, "c-rnti={}: Failed to allocate SRS PDU", ue_cfg.crnti);
  srs_slot_res_alloc.ul_res_grid.fill(get_srs_grant(ul_bwp_cfg, srs_res));

  return {.aperiodic_srs_res_trigger = aperiodic_srs_set.aperiodic_srs_res_trigger, .slot_offset = sl_offset};
}

bool srs_allocator_impl::alloc_srs_resource(slot_point srs_slot, unsigned cell_res_id)
{
  auto& slot_alloc = srs_allocation_ring[srs_slot.count()];

  ocudu_assert(cell_res_id < slot_alloc.size(),
               "Cell resource ID {} exceeds the bitset size {}",
               cell_res_id,
               slot_alloc.size());
  if (slot_alloc.test(cell_res_id)) {
    return false;
  }

  slot_alloc.set(cell_res_id);
  return true;
}

unsigned srs_allocator_impl::get_slot_idx(slot_point sl) const
{
  if (not cell_cfg.is_tdd()) {
    return 0U;
  }

  const unsigned tdd_period_slots = nof_slots_per_tdd_period(*cell_cfg.params.tdd_cfg);
  return sl.count() % tdd_period_slots;
}
