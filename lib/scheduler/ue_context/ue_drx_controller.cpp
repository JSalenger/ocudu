// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "ue_drx_controller.h"
#include "../ue_context/logical_channel_system.h"
#include "ocudu/support/ocudu_assert.h"

using namespace ocudu;

void drx_retx_timer_list::start(harq_id_t h_id, slot_point start_slot, unsigned duration)
{
  // A restart leaves the previous window of the process stopped.
  pending.set(h_id);
  ++generations[h_id];
  if (count == MAX_NOF_HARQS) {
    drop_stopped();
    ocudu_assert(count < MAX_NOF_HARQS, "DRX retransmission timer queue holds more than one timer per HARQ process");
  }

  // Windows mostly arrive in start order, so the new one usually goes at the back.
  unsigned pos = count;
  while (pos != 0 and start_slot < at(pos - 1).start) {
    at(pos) = at(pos - 1);
    --pos;
  }
  at(pos) = window{start_slot, static_cast<uint16_t>(duration), static_cast<uint8_t>(h_id), generations[h_id]};
  ++count;
}

void drx_retx_timer_list::stop(harq_id_t h_id)
{
  pending.reset(h_id);
}

void drx_retx_timer_list::reset()
{
  pending.reset();
  head  = 0;
  count = 0;
}

void drx_retx_timer_list::pop_front()
{
  head = (head + 1U) % MAX_NOF_HARQS;
  --count;
}

void drx_retx_timer_list::drop_stopped()
{
  unsigned kept = 0;
  for (unsigned i = 0; i != count; ++i) {
    if (is_live(at(i))) {
      at(kept++) = at(i);
    }
  }
  count = kept;
}

bool drx_retx_timer_list::update(slot_point sl)
{
  // Ended and stopped timers leave the front. An ended timer is dropped before slot_point wraparound could make it
  // look current again.
  while (count != 0) {
    const window& front = at(0);
    if (not is_live(front)) {
      pop_front();
      continue;
    }
    const int elapsed = sl - front.start;
    if (elapsed >= static_cast<int>(front.duration)) {
      pending.reset(front.h_id);
      pop_front();
      continue;
    }
    // The other windows start no earlier, so a timer runs only if the front one has started.
    return elapsed >= 0;
  }
  return false;
}

ue_drx_controller::ue_drx_controller(subcarrier_spacing                 scs_common_,
                                     std::chrono::milliseconds          conres_timer_,
                                     const std::optional<drx_config>&   drx_cfg_,
                                     ue_logical_channel_repository_view ul_lc_mng_,
                                     std::optional<slot_point>          ul_ccch_slot_rx_,
                                     ocudulog::basic_logger&            logger_) :
  scs_common(scs_common_),
  conres_timer(conres_timer_),
  ul_lc_mng(ul_lc_mng_),
  ul_ccch_slot_rx(ul_ccch_slot_rx_),
  logger(logger_)
{
  reconfigure(drx_cfg_);
}

void ue_drx_controller::reconfigure(const std::optional<drx_config>& new_drx_cfg)
{
  if (drx_cfg == new_drx_cfg) {
    // Nothing happens.
    return;
  }
  if (not new_drx_cfg.has_value()) {
    // DRX is disabled. Clear the Active Time state, so that DRX enabled again starts from none. The UE repository
    // stops the retransmission timers of the serving cells.
    drx_cfg.reset();
    active_time_end = {};
    return;
  }

  drx_cfg = new_drx_cfg;

  const unsigned nof_slots_per_sf = get_nof_slots_per_subframe(scs_common);

  // Convert milliseconds to slots.
  active_window_period = drx_cfg.value().long_cycle.count() * nof_slots_per_sf;
  unsigned win_start   = drx_cfg.value().long_start_offset.count() * nof_slots_per_sf;
  active_window        = {win_start, win_start + drx_cfg.value().on_duration_timer.count() * nof_slots_per_sf};
  inactivity_dur       = drx_cfg.value().inactivity_timer.count() * nof_slots_per_sf;
}

bool ue_drx_controller::expire_retx_timers(slot_point sl, ue_drx_retx_timers& cell_timers) const
{
  if (not drx_cfg.has_value()) {
    return false;
  }

  // Both lists are updated, so neither keeps an expired timer.
  const bool dl_running = cell_timers.dl.update(sl);
  const bool ul_running = cell_timers.ul.update(sl);
  return dl_running or ul_running;
}

void ue_drx_controller::slot_indication(slot_point dl_slot, bool retx_timer_running_)
{
  retx_timer_running = retx_timer_running_;
  if (not drx_cfg.has_value()) {
    return;
  }

  if (active_time_end.valid() and dl_slot >= active_time_end) {
    active_time_end = {};
  }

  if (not active_time_end.valid()) {
    const unsigned slot_mod                  = dl_slot.count() % active_window_period;
    bool is_slot_in_on_duration_timer_window = slot_mod >= active_window.start() and slot_mod < active_window.stop();
    if (not is_slot_in_on_duration_timer_window and active_window.stop() >= active_window_period) {
      // We must also check the interval [0, window_end % window_period).
      is_slot_in_on_duration_timer_window = slot_mod < active_window.stop() % active_window_period;
    }

    if (is_slot_in_on_duration_timer_window) {
      // "the Active Time includes the time while [...] drx-onDuration [...] is running."
      slot_point new_end = dl_slot + (active_window.stop() - slot_mod);
      active_time_end    = new_end;
    }
  }
}

bool ue_drx_controller::is_pdcch_enabled() const
{
  if (not drx_cfg.has_value()) {
    return true;
  }

  return is_active_time();
}

bool ue_drx_controller::is_active_time() const
{
  if (active_time_end.valid()) {
    // active_time_end is set during drx-onDurationTimer or drx-InactivityTimer.
    return true;
  }

  if (ul_lc_mng.has_pending_sr()) {
    // "the Active Time includes the time while [...] a Scheduling Request is sent on PUCCH and is pending"
    return true;
  }

  // Active Time includes a running drx-RetransmissionTimerDL or drx-RetransmissionTimerUL on any serving cell of the
  // DRX group, as per TS 38.321, Section 5.7.
  return retx_timer_running;
}
void ue_drx_controller::update_inactivity_timer(slot_point pdcch_slot)
{
  if (inactivity_dur != 0) {
    // "  2> if the PDCCH indicates a new transmission (DL or UL) [...] start or restart drx-InactivityTimer in the
    //       first symbol after the end of the PDCCH reception." A retransmission does not.
    slot_point inactivity_timer_end_slot = pdcch_slot + inactivity_dur;

    if (not active_time_end.valid() or active_time_end < inactivity_timer_end_slot) {
      active_time_end = inactivity_timer_end_slot;
    }
  }
}

void ue_drx_controller::on_new_dl_pdcch_alloc(slot_point          pdcch_slot,
                                              ue_drx_retx_timers& cell_timers,
                                              harq_id_t           h_id,
                                              bool                is_new_tx)
{
  if (not drx_cfg.has_value()) {
    return;
  }

  // "1> if the MAC entity is in Active Time
  if (not is_active_time()) {
    return;
  }

  if (is_new_tx) {
    update_inactivity_timer(pdcch_slot);
  }

  // "  2> if the PDCCH indicates a DL transmission:
  // "    3> stop the drx-RetransmissionTimerDL for the corresponding HARQ process(es) whose HARQ feedback is reported;
  cell_timers.dl.stop(h_id);
}

void ue_drx_controller::on_new_ul_pdcch_alloc(slot_point          pdcch_slot,
                                              slot_point          pusch_slot,
                                              ue_drx_retx_timers& cell_timers,
                                              harq_id_t           h_id,
                                              ul_harq_mode        mode,
                                              bool                is_new_tx)
{
  if (not drx_cfg.has_value()) {
    return;
  }

  // "1> if the MAC entity is in Active Time
  if (not is_active_time()) {
    return;
  }

  if (is_new_tx) {
    update_inactivity_timer(pdcch_slot);
  }

  // "  2> if the PDCCH indicates a UL transmission:
  // "    3> start the drx-HARQ-RTT-TimerUL for the corresponding HARQ process in the first symbol after the end of
  //         the first transmission (within a bundle) of the corresponding PUSCH transmission;
  // "    3> stop the drx-RetransmissionTimerUL for the corresponding HARQ process.
  cell_timers.ul.stop(h_id);

  // [Implementation defined] drx-HARQ-RTT-TimerUL is always 0. In NTN, the UE adds the UE-gNB RTT, which the PUSCH
  // slot on the gNB DL clock already includes (TS 38.321, Section 5.7). A HARQ mode B process starts no timer.
  if (drx_cfg->retx_timer_ul != 0 and mode == ul_harq_mode::mode_a) {
    // "1> if a drx-HARQ-RTT-TimerUL expires:
    // "  2> start the drx-RetransmissionTimerUL for the corresponding HARQ process in the first symbol after the
    //       expiry of drx-HARQ-RTT-TimerUL.
    // The timer starts after the last PUSCH symbol, so it covers the PDCCHs of the retx_timer_ul slots that follow.
    cell_timers.ul.start(h_id, pusch_slot + 1, drx_cfg->retx_timer_ul);
  }
}

void ue_drx_controller::on_dl_harq_nack(slot_point uci_slot, ue_drx_retx_timers& cell_timers, harq_id_t h_id)
{
  if (not drx_cfg.has_value()) {
    return;
  }

  // "  2> if the PDCCH indicates a DL transmission:
  // "    3> start the drx-HARQ-RTT-TimerDL for the corresponding HARQ process in the first symbol after the end of the
  // "       corresponding transmission carrying the DL HARQ feedback;
  // [Implementation defined] drx-HARQ-RTT-TimerDL is always 0. In NTN, the UE adds the UE-gNB RTT, which the UCI
  // slot on the gNB DL clock already includes (TS 38.321, Section 5.7).
  if (drx_cfg->retx_timer_dl != 0) {
    // "1> if a drx-HARQ-RTT-TimerDL expires:
    // "  2> if the data of the corresponding HARQ process was not successfully decoded:
    // "    3> start the drx-RetransmissionTimerDL for the corresponding HARQ process in the first symbol after the
    // "       expiry of drx-HARQ-RTT-TimerDL.
    // The timer starts after the last PUCCH symbol, so it covers the PDCCHs of the retx_timer_dl slots that follow.
    cell_timers.dl.start(h_id, uci_slot + 1, drx_cfg->retx_timer_dl);
  }
}

void ue_drx_controller::on_con_res_start()
{
  if (not drx_cfg.has_value()) {
    return;
  }
  if (not ul_ccch_slot_rx.has_value() or not ul_ccch_slot_rx.value().valid()) {
    logger.error("Setting conRes timer but slot of UL-CCCH was not registered");
    return;
  }

  const unsigned conres_slots = conres_timer.count() * get_nof_slots_per_subframe(scs_common);

  // In NTN, the UE starts the timer after the Msg3 plus the UE-gNB RTT, which is the Msg3 slot on the gNB DL clock
  // (TS 38.321, Section 5.1.5).
  slot_point new_time_end = ul_ccch_slot_rx.value() + conres_slots;

  if (not active_time_end.valid() or active_time_end < new_time_end) {
    // "the Active Time includes the time while [...] ra-ContentionResolutionTimer [...] is running."
    active_time_end = new_time_end;
  }
}
