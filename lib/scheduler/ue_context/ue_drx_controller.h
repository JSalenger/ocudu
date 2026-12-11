// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "logical_channel_system.h"
#include "ocudu/adt/fixed_bitset.h"
#include "ocudu/ocudulog/logger.h"
#include "ocudu/ran/drx_config.h"
#include "ocudu/ran/harq_id.h"
#include "ocudu/ran/slot_point.h"
#include <array>
#include <optional>

namespace ocudu {

class cell_configuration;
class ue_cell_configuration;

/// drx-RetransmissionTimerDL or drx-RetransmissionTimerUL of the HARQ processes of one UE serving cell.
class drx_retx_timer_list
{
public:
  /// \brief Starts the timer of a HARQ process at the given slot, for \c duration slots.
  ///
  /// The timer keeps its length when DRX is reconfigured, as per TS 38.321, Section 5.11.
  void start(harq_id_t h_id, slot_point start_slot, unsigned duration);
  /// Stops the timer of a HARQ process.
  void stop(harq_id_t h_id);
  /// Stops every timer.
  void reset();
  /// \brief Stops the timers that ended by the given slot, and returns whether a timer runs at it.
  ///
  /// Called once per slot, with slots that do not go back.
  bool update(slot_point sl);

private:
  // Timer of one HARQ process, for duration slots from start.
  struct window {
    slot_point start;
    uint16_t   duration;
    uint8_t    h_id;
    // Start count of the process when the window was added. A window whose count is stale is a stopped timer.
    uint8_t generation;
  };

  bool    is_live(const window& w) const { return pending.test(w.h_id) and generations[w.h_id] == w.generation; }
  window& at(unsigned i) { return queue[(head + i) % MAX_NOF_HARQS]; }
  void    pop_front();
  void    drop_stopped();

  // Members read by every update() come first.
  uint8_t head  = 0;
  uint8_t count = 0;
  // HARQ processes whose timer is pending: started, and not yet stopped or ended.
  fixed_size_bitset<MAX_NOF_HARQS> pending;
  // Number of starts of each HARQ process, modulo 256.
  std::array<uint8_t, MAX_NOF_HARQS> generations = {};
  // Windows in the order of their start. Stopped timers stay until they reach the front, or the queue is full. A
  // HARQ process has at most one live window, so a full queue always holds stopped timers to drop.
  std::array<window, MAX_NOF_HARQS> queue;
};

/// \brief DRX retransmission timers of a UE serving cell.
///
/// A HARQ process ID is only unique within a serving cell, so each serving cell holds its own timers.
struct ue_drx_retx_timers {
  drx_retx_timer_list dl;
  drx_retx_timer_list ul;
};

/// Class that determines UE DRX active time.
class ue_drx_controller
{
public:
  ue_drx_controller(subcarrier_spacing                 scs_common,
                    std::chrono::milliseconds          conres_timer,
                    const std::optional<drx_config>&   drx_cfg,
                    ue_logical_channel_repository_view ul_lc_mng,
                    std::optional<slot_point>          ul_ccch_slot_rx,
                    ocudulog::basic_logger&            logger);

  /// Update UE DRX configuration.
  void reconfigure(const std::optional<drx_config>& new_drx_cfg);

  /// Stops the expired retransmission timers of a UE serving cell, and returns whether one runs at the given
  /// slot. Without DRX, no timer runs.
  bool expire_retx_timers(slot_point sl, ue_drx_retx_timers& cell_timers) const;

  /// \brief Update DRX controller state.
  ///
  /// \param retx_timer_running Whether a retransmission timer runs at \c dl_slot on any serving cell of the UE.
  void slot_indication(slot_point dl_slot, bool retx_timer_running);

  /// Determines whether the PDCCH can be allocated for a given slot.
  bool is_pdcch_enabled() const;

  /// Whether the UE has a DRX configuration.
  bool is_drx_configured() const { return drx_cfg.has_value(); }

  /// \brief Update DRX active time based on new DL PDCCH allocations.
  ///
  /// \param is_new_tx Whether the PDCCH schedules a new transmission, rather than a retransmission.
  void on_new_dl_pdcch_alloc(slot_point pdcch_slot, ue_drx_retx_timers& cell_timers, harq_id_t h_id, bool is_new_tx);

  /// \brief Update DRX active time based on new UL PDCCH allocations.
  ///
  /// \param is_new_tx Whether the PDCCH schedules a new transmission, rather than a retransmission.
  void on_new_ul_pdcch_alloc(slot_point          pdcch_slot,
                             slot_point          pusch_slot,
                             ue_drx_retx_timers& cell_timers,
                             harq_id_t           h_id,
                             ul_harq_mode        mode,
                             bool                is_new_tx);

  /// Update DRX active time based on a PUCCH HARQ NACK.
  void on_dl_harq_nack(slot_point uci_slot, ue_drx_retx_timers& cell_timers, harq_id_t h_id);

  /// Update DRX active time based on ContentionResolutionTimer.
  void on_con_res_start();

private:
  /// Whether the UE is within DRX active time.
  bool is_active_time() const;
  void update_inactivity_timer(slot_point pdcch_slot);

  const subcarrier_spacing           scs_common;
  std::chrono::milliseconds          conres_timer;
  ue_logical_channel_repository_view ul_lc_mng;
  std::optional<slot_point>          ul_ccch_slot_rx;
  ocudulog::basic_logger&            logger;

  // Current UE DRX config.
  std::optional<drx_config> drx_cfg;

  // Converted config parameters from milliseconds to slots.
  unsigned           active_window_period;
  interval<unsigned> active_window;
  unsigned           inactivity_dur;

  // End slot for the active window. When invalid, the UE is not in active window.
  slot_point active_time_end;

  // Whether a retransmission timer runs on a serving cell of the UE at the slot of the last slot_indication.
  bool retx_timer_running = false;
};

} // namespace ocudu
