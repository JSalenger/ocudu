// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/du/du_cell_config.h"
#include "ocudu/du/du_high/du_manager/du_configurator.h"
#include "ocudu/mac/mac_subframe_time_mapper.h"
#include "ocudu/ocudulog/ocudulog.h"
#include "ocudu/ran/slot_point.h"
#include "ocudu/support/executors/task_executor.h"
#include "ocudu/support/timers.h"
#include <optional>
#include <vector>

namespace ocudu {
namespace odu {

/// Returns the first slot of the SI window of the given SI message that starts at or after \c min_slot.
///
/// \param[in] min_slot Earliest acceptable window start.
/// \param[in] si_period_rf SI periodicity, in radio frames.
/// \param[in] si_window_len_slots SI window length, in slots.
/// \param[in] si_msg_order Order of the SI message in \c schedulingInfoList, starting at 1.
slot_point next_si_window_start(slot_point min_slot,
                                unsigned   si_period_rf,
                                unsigned   si_window_len_slots,
                                unsigned   si_msg_order);

/// \brief Wall-clock time of the first radio frame boundary at or after the end of an SI window.
///
/// \c timeInfoUTC of SIB9 is the UTC time of this boundary, as per TS 38.331, Section 6.3.1.
/// \param[in] window_start First slot of the SI window.
/// \param[in] si_window_len_slots SI window length, in slots.
/// \param[in] ref_slot Slot with a known wall-clock time.
/// \param[in] ref_time Wall-clock time of \c ref_slot.
std::chrono::system_clock::time_point si_window_end_frame_boundary_time(slot_point                           window_start,
                                                                        unsigned                             si_window_len_slots,
                                                                        slot_point                           ref_slot,
                                                                        std::chrono::system_clock::time_point ref_time);

/// \brief Keeps the SIB9 time of day of the cells that broadcast it up to date.
///
/// Once per SI period, it works out the UTC time at the end of an upcoming SI window from the host clock and the slot to
/// time mapping of the MAC, and hands the re-packed SI message to the DU manager. The host clock is expected to be
/// disciplined, e.g. by NTP or a GPSDO.
class sib9_time_updater
{
public:
  sib9_time_updater(const std::vector<du_cell_config>& cells,
                    const mac_subframe_time_mapper&    time_mapper,
                    du_configurator&                   configurator,
                    timer_manager&                     timers,
                    task_executor&                     exec);

  /// Whether any cell of the DU broadcasts SIB9.
  bool has_cells() const { return not cell_ctxts.empty(); }

  /// Arms the periodic updates.
  void start();

  /// Disarms the periodic updates.
  void stop();

private:
  struct cell_context {
    nr_cell_global_id_t        nr_cgi;
    subcarrier_spacing         scs;
    sib9_info                  sib9;
    unsigned                   si_period_rf;
    unsigned                   si_window_len_slots;
    unsigned                   si_msg_order;
    std::optional<slot_point>  last_window_start;
    unique_timer               timer;
  };

  void update_cell(cell_context& ctx);

  const mac_subframe_time_mapper& time_mapper;
  du_configurator&                configurator;
  ocudulog::basic_logger&         logger;
  std::vector<cell_context>       cell_ctxts;
};

} // namespace odu
} // namespace ocudu
