// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "sib9_time_updater.h"
#include "du_manager/converters/asn1_sys_info_packer.h"
#include "ocudu/ran/sib/sib9_time_info.h"

using namespace ocudu;
using namespace odu;

/// Number of radio frames between a periodic update and the SI window it prepares. It leaves time for the update to go
/// through the DU manager and the MAC.
static constexpr unsigned update_lead_frames = 4;

slot_point odu::next_si_window_start(slot_point min_slot,
                                     unsigned   si_period_rf,
                                     unsigned   si_window_len_slots,
                                     unsigned   si_msg_order)
{
  // As per TS 38.331, Section 5.2.2.3.2, the window starts at slot a = x mod N of the radio frame with SFN mod T =
  // floor(x / N), where x = (n - 1) * w, N is the number of slots per radio frame and T the SI periodicity.
  const unsigned slots_per_frame = min_slot.nof_slots_per_frame();
  const unsigned period_slots    = si_period_rf * slots_per_frame;
  const unsigned offset          = ((si_msg_order - 1) * si_window_len_slots) % period_slots;
  const unsigned current_offset  = (min_slot.sfn() % si_period_rf) * slots_per_frame + min_slot.slot_index();
  const unsigned delta           = (period_slots + offset - current_offset) % period_slots;
  return min_slot + delta;
}

std::chrono::system_clock::time_point
odu::si_window_end_frame_boundary_time(slot_point                           window_start,
                                       unsigned                             si_window_len_slots,
                                       slot_point                           ref_slot,
                                       std::chrono::system_clock::time_point ref_time)
{
  const unsigned slots_per_frame = window_start.nof_slots_per_frame();
  slot_point     boundary        = window_start + si_window_len_slots;
  if (boundary.slot_index() != 0) {
    boundary += slots_per_frame - boundary.slot_index();
  }
  const int64_t slot_duration_ns = 1'000'000LL / static_cast<int64_t>(window_start.nof_slots_per_subframe());
  const int64_t slot_diff        = static_cast<int64_t>(boundary - ref_slot);
  return ref_time + std::chrono::duration_cast<std::chrono::system_clock::duration>(
                        std::chrono::nanoseconds{slot_diff * slot_duration_ns});
}

sib9_time_updater::sib9_time_updater(const std::vector<du_cell_config>& cells,
                                     const mac_subframe_time_mapper&    time_mapper_,
                                     du_configurator&                   configurator_,
                                     timer_manager&                     timers,
                                     task_executor&                     exec) :
  time_mapper(time_mapper_), configurator(configurator_), logger(ocudulog::fetch_basic_logger("DU"))
{
  cell_ctxts.reserve(cells.size());
  for (const du_cell_config& cell : cells) {
    if (not cell.si.si_config.has_value()) {
      continue;
    }
    const auto& si_msgs = cell.si.si_config->si_sched_info;
    for (unsigned i = 0, e = si_msgs.size(); i != e; ++i) {
      const auto sib_it = std::find(si_msgs[i].sib_mapping_info.begin(), si_msgs[i].sib_mapping_info.end(), sib_type::sib9);
      if (sib_it == si_msgs[i].sib_mapping_info.end()) {
        continue;
      }
      const auto sib_cfg = std::find_if(cell.si.si_config->sibs.begin(), cell.si.si_config->sibs.end(), [](const auto& s) {
        return get_sib_info_type(s.content) == sib_type::sib9;
      });
      if (sib_cfg == cell.si.si_config->sibs.end()) {
        continue;
      }
      cell_ctxts.push_back(cell_context{cell.nr_cgi,
                                        cell.ran.dl_cfg_common.init_dl_bwp.generic_params.scs,
                                        std::get<sib9_info>(sib_cfg->content),
                                        si_msgs[i].si_period_radio_frames,
                                        cell.si.si_config->si_window_len_slots,
                                        i + 1,
                                        std::nullopt,
                                        timers.create_unique_timer(exec)});
      break;
    }
  }
}

void sib9_time_updater::start()
{
  for (cell_context& ctx : cell_ctxts) {
    ctx.timer.set(std::chrono::milliseconds(ctx.si_period_rf * 10), [this, &ctx]() {
      update_cell(ctx);
      ctx.timer.run();
    });
    ctx.timer.run();
    update_cell(ctx);
  }
}

void sib9_time_updater::stop()
{
  for (cell_context& ctx : cell_ctxts) {
    ctx.timer.stop();
  }
}

void sib9_time_updater::update_cell(cell_context& ctx)
{
  const std::optional<mac_slot_time_info> mapping = time_mapper.get_last_mapping(ctx.scs);
  if (not mapping.has_value() or not mapping->sl_tx.valid()) {
    return;
  }

  slot_point window_start = next_si_window_start(
      mapping->sl_tx + update_lead_frames * mapping->sl_tx.nof_slots_per_frame(), ctx.si_period_rf, ctx.si_window_len_slots, ctx.si_msg_order);
  if (ctx.last_window_start.has_value() and window_start <= *ctx.last_window_start) {
    // The window was already prepared by the previous update: take the next one.
    window_start = *ctx.last_window_start + ctx.si_period_rf * window_start.nof_slots_per_frame();
  }
  ctx.last_window_start = window_start;

  const auto boundary_time =
      si_window_end_frame_boundary_time(window_start, ctx.si_window_len_slots, mapping->sl_tx, mapping->time_point);
  // The boundary is a multiple of 10 ms on the true UTC axis: round away the jitter of the mapping.
  const uint64_t time_info_utc = to_sib9_time_info_utc(boundary_time + std::chrono::milliseconds(5));

  du_cell_ntn_param_update_request cell_req;
  cell_req.nr_cgi  = ctx.nr_cgi;
  cell_req.sib_idx = sib_type::sib9;
  cell_req.slot    = window_start;
  cell_req.si_messages.push_back(asn1_packer::pack_sib9_si_message(ctx.sib9, time_info_utc));

  du_ntn_param_update_request req;
  req.cells.push_back(std::move(cell_req));
  logger.debug("SIB9 time update: cell={:#x} window_start={} timeInfoUTC={}", ctx.nr_cgi.nci, window_start, time_info_utc);
  configurator.handle_ntn_param_update(std::move(req));
}
