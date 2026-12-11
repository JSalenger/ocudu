// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "../test_utils/sched_random_utils.h"
#include "lib/scheduler/config/logical_channel_config_pool.h"
#include "lib/scheduler/ue_context/logical_channel_system.h"
#include "lib/scheduler/ue_context/ue_drx_controller.h"
#include "tests/ocudu_test_requirements.h"
#include "tests/test_doubles/utils/test_rng.h"
#include "ocudu/ocudulog/ocudulog.h"
#include <gtest/gtest.h>

using namespace ocudu;

using msec = std::chrono::milliseconds;

class base_ue_drx_controller_test
{
protected:
  base_ue_drx_controller_test(const std::optional<drx_config>& drx_cfg_) :
    drx_cfg(drx_cfg_), ue_lc_chs(lc_ch_sys.create_ue(to_du_ue_index(0), scs, cfg_pool.create({})))
  {
    OCUDU_TEST_REQUIREMENTS("MVP-FUNC-SVCS-16-6");
  }

  void tick()
  {
    // As the UE does, every serving cell ticks its timers before the DRX controller.
    bool retx_timer_running = drx.expire_retx_timers(next_slot, cell_timers);
    for (ue_drx_retx_timers* scell : scells) {
      retx_timer_running |= drx.expire_retx_timers(next_slot, *scell);
    }
    drx.slot_indication(next_slot, retx_timer_running);
    cur_slot = next_slot;
    ++next_slot;
  }

  const subcarrier_spacing        scs          = subcarrier_spacing::kHz30;
  const std::chrono::milliseconds conres_timer = msec{64};
  std::optional<drx_config>       drx_cfg;
  logical_channel_config_pool     cfg_pool;
  logical_channel_system          lc_ch_sys;
  ue_logical_channel_repository   ue_lc_chs;
  slot_point                      ul_ccch_slot{to_numerology_value(scs), 0};
  ocudulog::basic_logger&         logger = ocudulog::fetch_basic_logger("SCHED");
  ue_drx_controller               drx{scs, conres_timer, drx_cfg, ue_lc_chs.view(), ul_ccch_slot, logger};
  ue_drx_retx_timers              cell_timers;
  // Timers of the SCells of the UE.
  std::vector<ue_drx_retx_timers*> scells;

  const unsigned period_slots = drx_cfg.has_value() ? drx_cfg->long_cycle.count() * get_nof_slots_per_subframe(scs) : 0;
  const unsigned offset_slot =
      drx_cfg.has_value() ? drx_cfg->long_start_offset.count() * get_nof_slots_per_subframe(scs) : 0;
  const unsigned on_dur_slots =
      drx_cfg.has_value() ? drx_cfg->on_duration_timer.count() * get_nof_slots_per_subframe(scs) : 0;
  const unsigned inactivity_slots =
      drx_cfg.has_value() ? drx_cfg->inactivity_timer.count() * get_nof_slots_per_subframe(scs) : 0;

  slot_point next_slot{test_helper::generate_random_slot_point(scs)};
  slot_point cur_slot;
};

class drx_disabled_ue_drx_controller_test : public base_ue_drx_controller_test, public testing::Test
{
protected:
  drx_disabled_ue_drx_controller_test() : base_ue_drx_controller_test(std::nullopt) {}
};

TEST_F(drx_disabled_ue_drx_controller_test, when_no_drx_config_provided_pdcch_is_always_available)
{
  static constexpr unsigned nof_tests = 16;
  for (unsigned i = 0; i != nof_tests; ++i) {
    tick();
    ASSERT_TRUE(drx.is_pdcch_enabled());
  }
}

class ue_drx_controller_test : public base_ue_drx_controller_test, public testing::Test
{
protected:
  ue_drx_controller_test() : base_ue_drx_controller_test(drx_config{msec{80}, msec{10}, msec{20}, msec{10}}) {}
};

TEST_F(ue_drx_controller_test, when_drx_config_provided_slot_offset_and_on_duration_are_respected)
{
  for (unsigned i = 0; i != period_slots; ++i) {
    tick();

    const unsigned slot_mod         = cur_slot.count() % period_slots;
    bool           enabled          = drx.is_pdcch_enabled();
    bool           in_active_window = slot_mod >= offset_slot and slot_mod < (offset_slot + on_dur_slots);

    ASSERT_EQ(enabled, in_active_window);
  }
}

TEST_F(ue_drx_controller_test, when_pdcch_sent_then_on_duration_extended_by_inactivity_timer)
{
  next_slot = slot_point{to_numerology_value(scs), 0};

  // Make sure drx-InactivityTimer stops after drx-onDurationTimer.
  const unsigned pdcch_idx  = test_rng::uniform_int<unsigned>(offset_slot + on_dur_slots - inactivity_slots + 1,
                                                             offset_slot + on_dur_slots - 1);
  const unsigned active_end = pdcch_idx + inactivity_slots;

  for (unsigned i = 0; i != period_slots; ++i) {
    tick();

    if (i == pdcch_idx) {
      // Note: for DL PDCCH grants `pxsch_slot` is ignored.
      drx.on_new_dl_pdcch_alloc(cur_slot, cell_timers, to_harq_id(0), true);
    }

    bool enabled = drx.is_pdcch_enabled();
    if (i < offset_slot) {
      ASSERT_FALSE(enabled);
    } else if (i < active_end) {
      ASSERT_TRUE(enabled) << fmt::format(
          "Failed active window detection at slot_mod={}, window=[{},{})", i, offset_slot, active_end);
    } else {
      ASSERT_FALSE(enabled) << fmt::format(
          "Failed inactive window detection at slot_mod={}, window=[{},{})", i, offset_slot, active_end);
    }
  }
}

TEST_F(ue_drx_controller_test, when_retx_pdcch_sent_then_inactivity_timer_does_not_start)
{
  next_slot = slot_point{to_numerology_value(scs), 0};

  // "if the PDCCH indicates a new transmission [...] start or restart drx-InactivityTimer". A retransmission at the
  // last slot of drx-onDurationTimer does not extend the Active Time.
  const unsigned           pdcch_idx = offset_slot + on_dur_slots - 1;
  const interval<unsigned> on_dur{offset_slot, offset_slot + on_dur_slots};

  for (unsigned i = 0; i != period_slots; ++i) {
    tick();

    if (i == pdcch_idx) {
      drx.on_new_dl_pdcch_alloc(cur_slot, cell_timers, to_harq_id(0), false);
      drx.on_new_ul_pdcch_alloc(cur_slot, cur_slot + 4, cell_timers, to_harq_id(1), ul_harq_mode::mode_a, false);
    }

    ASSERT_EQ(drx.is_pdcch_enabled(), on_dur.contains(i))
        << fmt::format("Failed window detection at slot_mod={}, on_dur={}", i, on_dur);
  }
}

TEST_F(ue_drx_controller_test, when_sr_is_pending_then_drx_is_in_active_time)
{
  ue_lc_chs.handle_sr_indication(cur_slot);

  for (unsigned i = 0; i != period_slots; ++i) {
    tick();

    ASSERT_TRUE(drx.is_pdcch_enabled());
  }

  ue_lc_chs.reset_sr_indication();

  for (unsigned i = 0; i != period_slots; ++i) {
    tick();

    const unsigned slot_mod         = cur_slot.count() % period_slots;
    bool           enabled          = drx.is_pdcch_enabled();
    bool           in_active_window = slot_mod >= offset_slot and slot_mod < (offset_slot + on_dur_slots);

    ASSERT_EQ(enabled, in_active_window);
  }
}

TEST_F(ue_drx_controller_test, when_conres_timer_is_running_then_drx_is_active)
{
  next_slot = slot_point{to_numerology_value(scs), 0};

  const unsigned con_res_timer_slots = conres_timer.count() * get_nof_slots_per_subframe(scs);

  drx.on_con_res_start();

  for (unsigned i = 0; i != con_res_timer_slots; ++i) {
    tick();
    ASSERT_TRUE(drx.is_pdcch_enabled()) << "DRX should be active while ra-ConResTimer is running";
  }

  for (unsigned i = 0; i != period_slots; ++i) {
    tick();

    const unsigned slot_mod         = cur_slot.count() % period_slots;
    bool           enabled          = drx.is_pdcch_enabled();
    bool           in_active_window = slot_mod >= offset_slot and slot_mod < (offset_slot + on_dur_slots);

    ASSERT_EQ(enabled, in_active_window);
  }
}

TEST_F(ue_drx_controller_test, when_drx_is_released_and_enabled_again_then_inactivity_timer_is_not_running)
{
  next_slot = slot_point{to_numerology_value(scs), 0};

  // The PDCCH starts drx-InactivityTimer past drx-onDurationTimer. Releasing DRX drops it.
  const unsigned           pdcch_idx   = offset_slot + on_dur_slots - 1;
  const unsigned           release_idx = pdcch_idx + 1;
  const interval<unsigned> on_dur{offset_slot, offset_slot + on_dur_slots};

  for (unsigned i = 0; i != 2 * period_slots; ++i) {
    tick();

    if (i == pdcch_idx) {
      drx.on_new_dl_pdcch_alloc(cur_slot, cell_timers, to_harq_id(0), true);
    }
    if (i == release_idx) {
      const drx_config cfg = *drx_cfg;
      drx.reconfigure(std::nullopt);
      ASSERT_TRUE(drx.is_pdcch_enabled());
      drx.reconfigure(cfg);
    }

    ASSERT_EQ(drx.is_pdcch_enabled(), on_dur.contains(i % period_slots))
        << fmt::format("Failed window detection at i={}, on_dur={}", i, on_dur);
  }
}

// Use
class ue_drx_controller_slot_point_limit_test : public base_ue_drx_controller_test, public testing::Test
{
protected:
  ue_drx_controller_slot_point_limit_test() :
    base_ue_drx_controller_test(drx_config{msec{10240}, msec{10000}, msec{800}, msec{0}})
  {
  }
};

TEST_F(ue_drx_controller_slot_point_limit_test,
       when_on_duration_window_end_is_higher_than_slot_point_period_the_window_is_respected)
{
  next_slot = slot_point{to_numerology_value(scs), 0};

  // For this test we want to force part of the window to fall on the next period.
  ASSERT_GT(offset_slot + on_dur_slots, period_slots);
  for (unsigned i = 0; i != 2 * period_slots; ++i) {
    tick();

    const unsigned slot_mod         = cur_slot.count() % period_slots;
    bool           enabled          = drx.is_pdcch_enabled();
    bool           in_active_window = slot_mod >= offset_slot or slot_mod < (offset_slot + on_dur_slots) % period_slots;
    ASSERT_EQ(enabled, in_active_window);
  }
}

class ue_drx_controller_no_inactivity_test : public base_ue_drx_controller_test, public testing::Test
{
protected:
  ue_drx_controller_no_inactivity_test() :
    base_ue_drx_controller_test(drx_config{msec{80}, msec{20}, msec{20}, msec{0}})
  {
  }
};

TEST_F(ue_drx_controller_no_inactivity_test, when_pdcch_received_then_activity_is_not_extended)
{
  for (unsigned i = 0; i != period_slots; ++i) {
    tick();

    const unsigned slot_mod         = cur_slot.count() % period_slots;
    bool           enabled          = drx.is_pdcch_enabled();
    bool           in_active_window = slot_mod >= offset_slot and slot_mod < (offset_slot + on_dur_slots);

    if (in_active_window) {
      // New PDCCH took place but it has no effect in active time.
      // Note: for DL PDCCH grants `pxsch_slot` is ignored.
      this->drx.on_new_dl_pdcch_alloc(cur_slot, cell_timers, to_harq_id(0), true);
    }

    ASSERT_EQ(enabled, in_active_window);
  }
}

class ue_drx_controller_retx_ul_test : public base_ue_drx_controller_test, public testing::Test
{
protected:
  ue_drx_controller_retx_ul_test() :
    base_ue_drx_controller_test(drx_config{msec{80}, msec{20}, msec{20}, msec{0}, 0, 20})
  {
  }
};

TEST_F(ue_drx_controller_retx_ul_test, when_pdcch_sent_then_on_duration_extended_by_retx_timer_ul)
{
  next_slot = slot_point{to_numerology_value(scs), 0};

  static constexpr unsigned k2 = 4;
  // Make sure drx-RetransmissionTimerUL stops after drx-onDurationTimer.
  const unsigned pusch_idx = test_rng::uniform_int<unsigned>(offset_slot + on_dur_slots - drx_cfg->retx_timer_ul + 1,
                                                             offset_slot + on_dur_slots - 1);
  const unsigned pdcch_idx = pusch_idx - k2;
  ASSERT_TRUE(pdcch_idx > offset_slot);
  // drx-RetransmissionTimerUL covers the PDCCHs of the retx_timer_ul slots after the PUSCH.
  const unsigned active_end = pusch_idx + 1 + drx_cfg->retx_timer_ul;

  for (unsigned i = 0; i != period_slots; ++i) {
    tick();

    if (i == pdcch_idx) {
      drx.on_new_ul_pdcch_alloc(cur_slot, cur_slot + k2, cell_timers, to_harq_id(0), ul_harq_mode::mode_a, true);
    }

    bool enabled = drx.is_pdcch_enabled();
    if (i < offset_slot) {
      ASSERT_FALSE(enabled);
    } else if (i < active_end) {
      ASSERT_TRUE(enabled) << fmt::format(
          "Failed active window detection at slot_mod={}, window=[{},{})", i, offset_slot, active_end);
    } else {
      ASSERT_FALSE(enabled) << fmt::format(
          "Failed inactive window detection at slot_mod={}, window=[{},{})", i, offset_slot, active_end);
    }
  }
}

TEST_F(ue_drx_controller_retx_ul_test, when_pdcch_sent_for_harq_mode_b_then_retx_timer_ul_does_not_start)
{
  next_slot = slot_point{to_numerology_value(scs), 0};

  static constexpr unsigned k2 = 4;
  // The PUSCH ends close enough to the end of drx-onDurationTimer for a retransmission timer to outlive it.
  const unsigned pusch_idx  = offset_slot + on_dur_slots - 1;
  const unsigned pdcch_idx  = pusch_idx - k2;
  const unsigned active_end = offset_slot + on_dur_slots;

  for (unsigned i = 0; i != period_slots; ++i) {
    tick();

    if (i == pdcch_idx) {
      drx.on_new_ul_pdcch_alloc(cur_slot, cur_slot + k2, cell_timers, to_harq_id(0), ul_harq_mode::mode_b, true);
    }

    const bool enabled = drx.is_pdcch_enabled();
    ASSERT_EQ(enabled, i >= offset_slot and i < active_end)
        << fmt::format("Failed window detection at slot_mod={}, window=[{},{})", i, offset_slot, active_end);
  }
}

TEST_F(ue_drx_controller_retx_ul_test, when_pusch_is_far_from_pdcch_then_ue_is_inactive_until_retx_timer_ul_starts)
{
  next_slot = slot_point{to_numerology_value(scs), 0};

  // An NTN Koffset and k_mac push the PUSCH past the end of drx-onDurationTimer.
  static constexpr unsigned ul_delay  = 60;
  const unsigned            pdcch_idx = offset_slot + 5;
  const unsigned            pusch_idx = pdcch_idx + ul_delay;
  const interval<unsigned>  on_dur{offset_slot, offset_slot + on_dur_slots};
  const interval<unsigned>  retx_win{pusch_idx + 1, pusch_idx + 1 + drx_cfg->retx_timer_ul};
  ASSERT_GT(retx_win.start(), on_dur.stop());
  ASSERT_LT(retx_win.stop(), period_slots);

  for (unsigned i = 0; i != period_slots; ++i) {
    tick();

    if (i == pdcch_idx) {
      drx.on_new_ul_pdcch_alloc(cur_slot, cur_slot + ul_delay, cell_timers, to_harq_id(0), ul_harq_mode::mode_a, true);
    }

    ASSERT_EQ(drx.is_pdcch_enabled(), on_dur.contains(i) or retx_win.contains(i))
        << fmt::format("Failed window detection at slot_mod={}, on_dur={}, retx_win={}", i, on_dur, retx_win);
  }
}

TEST_F(ue_drx_controller_retx_ul_test, when_harq_process_is_granted_again_then_its_retx_timer_ul_stops_until_new_pusch)
{
  next_slot = slot_point{to_numerology_value(scs), 0};

  // The retransmission grant comes after the first PUSCH, as per TS 38.214, Section 6.1, while the first window runs
  // past drx-onDurationTimer. It stops that timer, and a new one starts after the new PUSCH (TS 38.321, Section 5.7).
  static constexpr unsigned first_ul_delay  = 40;
  static constexpr unsigned second_ul_delay = 30;
  const unsigned            first_pdcch_idx = offset_slot + 5;
  const unsigned            first_pusch_idx = first_pdcch_idx + first_ul_delay;
  const interval<unsigned>  on_dur{offset_slot, offset_slot + on_dur_slots};
  const interval<unsigned>  first_win{first_pusch_idx + 1, first_pusch_idx + 1 + drx_cfg->retx_timer_ul};
  const unsigned            second_pdcch_idx = first_win.start() + 4;
  const unsigned            second_pusch_idx = second_pdcch_idx + second_ul_delay;
  const interval<unsigned>  second_win{second_pusch_idx + 1, second_pusch_idx + 1 + drx_cfg->retx_timer_ul};
  ASSERT_GT(first_win.start(), on_dur.stop());
  ASSERT_TRUE(first_win.contains(second_pdcch_idx));
  ASSERT_GT(second_win.start(), first_win.stop());
  ASSERT_LT(second_win.stop(), period_slots);

  for (unsigned i = 0; i != period_slots; ++i) {
    tick();

    if (i == first_pdcch_idx) {
      drx.on_new_ul_pdcch_alloc(
          cur_slot, cur_slot + first_ul_delay, cell_timers, to_harq_id(0), ul_harq_mode::mode_a, true);
    }
    if (i == second_pdcch_idx) {
      drx.on_new_ul_pdcch_alloc(
          cur_slot, cur_slot + second_ul_delay, cell_timers, to_harq_id(0), ul_harq_mode::mode_a, false);
    }

    // The UE monitors the whole slot of the second grant.
    const bool in_first_win = i >= first_win.start() and i <= second_pdcch_idx;
    ASSERT_EQ(drx.is_pdcch_enabled(), on_dur.contains(i) or in_first_win or second_win.contains(i))
        << fmt::format("Failed window detection at slot_mod={}, on_dur={}, first_win={}, second_win={}",
                       i,
                       on_dur,
                       first_win,
                       second_win);
  }
}

TEST_F(ue_drx_controller_retx_ul_test, when_another_cell_grants_the_same_harq_id_then_the_retx_timer_ul_keeps_running)
{
  next_slot = slot_point{to_numerology_value(scs), 0};

  // A HARQ process ID is only unique within a serving cell.
  ue_drx_retx_timers scell_timers;
  scells.push_back(&scell_timers);

  static constexpr unsigned ul_delay  = 60;
  const unsigned            pdcch_idx = offset_slot + 5;
  const interval<unsigned>  on_dur{offset_slot, offset_slot + on_dur_slots};
  const interval<unsigned>  pcell_win{pdcch_idx + ul_delay + 1, pdcch_idx + ul_delay + 1 + drx_cfg->retx_timer_ul};
  const interval<unsigned>  scell_win{pdcch_idx + 1 + ul_delay + 1,
                                     pdcch_idx + 1 + ul_delay + 1 + drx_cfg->retx_timer_ul};

  for (unsigned i = 0; i != period_slots; ++i) {
    tick();

    if (i == pdcch_idx) {
      drx.on_new_ul_pdcch_alloc(cur_slot, cur_slot + ul_delay, cell_timers, to_harq_id(0), ul_harq_mode::mode_a, true);
    }
    if (i == pdcch_idx + 1) {
      drx.on_new_ul_pdcch_alloc(cur_slot, cur_slot + ul_delay, scell_timers, to_harq_id(0), ul_harq_mode::mode_a, true);
    }

    ASSERT_EQ(drx.is_pdcch_enabled(), on_dur.contains(i) or pcell_win.contains(i) or scell_win.contains(i))
        << fmt::format("Failed window detection at slot_mod={}, on_dur={}, pcell_win={}, scell_win={}",
                       i,
                       on_dur,
                       pcell_win,
                       scell_win);
  }
}

TEST_F(ue_drx_controller_retx_ul_test, when_cell_is_removed_then_its_retx_timer_ul_no_longer_counts)
{
  next_slot = slot_point{to_numerology_value(scs), 0};

  ue_drx_retx_timers scell_timers;
  scells.push_back(&scell_timers);

  // The SCell's window would outlive drx-onDurationTimer, but the SCell is removed before it starts.
  static constexpr unsigned ul_delay  = 60;
  const unsigned            pdcch_idx = offset_slot + 5;
  const unsigned            rem_idx   = pdcch_idx + 1;
  const interval<unsigned>  on_dur{offset_slot, offset_slot + on_dur_slots};
  ASSERT_GT(pdcch_idx + ul_delay + 1 + drx_cfg->retx_timer_ul, on_dur.stop());

  for (unsigned i = 0; i != period_slots; ++i) {
    tick();

    if (i == pdcch_idx) {
      drx.on_new_ul_pdcch_alloc(cur_slot, cur_slot + ul_delay, scell_timers, to_harq_id(0), ul_harq_mode::mode_a, true);
    }
    if (i == rem_idx) {
      scells.clear();
    }

    ASSERT_EQ(drx.is_pdcch_enabled(), on_dur.contains(i))
        << fmt::format("Failed window detection at slot_mod={}, on_dur={}", i, on_dur);
  }
}

TEST_F(ue_drx_controller_retx_ul_test, when_retx_timer_ul_crosses_the_slot_point_wrap_then_its_window_is_respected)
{
  // drx-onDurationTimer ends 10 slots before the slot counter wraps, and the window of a PDCCH at its last slot
  // crosses the wrap.
  drx.reconfigure(drx_config{msec{80}, msec{70}, msec{5}, msec{0}, 0, 20});
  next_slot = slot_point{to_numerology_value(scs), 0} - 12;

  static constexpr unsigned k2        = 4;
  static constexpr unsigned pdcch_idx = 1;
  const interval<unsigned>  on_dur{0, pdcch_idx + 1};
  const interval<unsigned>  win{pdcch_idx + k2 + 1, pdcch_idx + k2 + 1 + 20};

  for (unsigned i = 0; i != win.stop() + 10; ++i) {
    tick();

    if (i == pdcch_idx) {
      drx.on_new_ul_pdcch_alloc(cur_slot, cur_slot + k2, cell_timers, to_harq_id(0), ul_harq_mode::mode_a, true);
    }

    ASSERT_EQ(drx.is_pdcch_enabled(), on_dur.contains(i) or win.contains(i))
        << fmt::format("Failed window detection at i={} slot={}, on_dur={}, win={}", i, cur_slot, on_dur, win);
  }
}

TEST_F(ue_drx_controller_retx_ul_test, when_drx_is_reconfigured_then_running_retx_timer_ul_keeps_its_length)
{
  next_slot = slot_point{to_numerology_value(scs), 0};

  // The window outlives drx-onDurationTimer, and new DRX parameters shorten drx-RetransmissionTimerUL while it runs.
  static constexpr unsigned k2         = 4;
  const unsigned            pdcch_idx  = offset_slot + on_dur_slots - k2 - 2;
  const unsigned            reconf_idx = pdcch_idx + k2 + 2;
  const interval<unsigned>  on_dur{offset_slot, offset_slot + on_dur_slots};
  const interval<unsigned>  win{pdcch_idx + k2 + 1, pdcch_idx + k2 + 1 + drx_cfg->retx_timer_ul};
  ASSERT_GT(win.stop(), on_dur.stop());

  for (unsigned i = 0; i != period_slots; ++i) {
    tick();

    if (i == pdcch_idx) {
      drx.on_new_ul_pdcch_alloc(cur_slot, cur_slot + k2, cell_timers, to_harq_id(0), ul_harq_mode::mode_a, true);
    }
    if (i == reconf_idx) {
      drx.reconfigure(drx_config{msec{80}, msec{20}, msec{20}, msec{0}, 0, 10});
    }

    // "apply the new value for timers when the timer is (re)started"
    ASSERT_EQ(drx.is_pdcch_enabled(), on_dur.contains(i) or win.contains(i))
        << fmt::format("Failed window detection at slot_mod={}, on_dur={}, win={}", i, on_dur, win);
  }
}

TEST_F(ue_drx_controller_retx_ul_test, when_pdcch_stops_the_only_running_retx_timer_ul_then_the_slot_stays_active)
{
  next_slot = slot_point{to_numerology_value(scs), 0};

  // After drx-onDurationTimer, only HARQ 0's window keeps the UE in Active Time. Its retransmission grant stops it,
  // but the UE monitors the whole slot, so a second grant in that slot is still received.
  static constexpr unsigned k2        = 4;
  const unsigned            pdcch_idx = offset_slot + on_dur_slots - k2 - 1;
  const unsigned            retx_idx  = offset_slot + on_dur_slots + 2;
  const interval<unsigned>  on_dur{offset_slot, offset_slot + on_dur_slots};
  const interval<unsigned>  h0_win{retx_idx + k2 + 1, retx_idx + k2 + 1 + drx_cfg->retx_timer_ul};
  // HARQ 1's PUSCH is later, so its window outlasts HARQ 0's.
  static constexpr unsigned h1_k2 = k2 + 3;
  const interval<unsigned>  h1_win{retx_idx + h1_k2 + 1, retx_idx + h1_k2 + 1 + drx_cfg->retx_timer_ul};

  for (unsigned i = 0; i != period_slots; ++i) {
    tick();

    if (i == pdcch_idx) {
      drx.on_new_ul_pdcch_alloc(cur_slot, cur_slot + k2, cell_timers, to_harq_id(0), ul_harq_mode::mode_a, true);
    }
    if (i == retx_idx) {
      ASSERT_FALSE(on_dur.contains(i));
      drx.on_new_ul_pdcch_alloc(cur_slot, cur_slot + k2, cell_timers, to_harq_id(0), ul_harq_mode::mode_a, false);
      ASSERT_TRUE(drx.is_pdcch_enabled());
      drx.on_new_ul_pdcch_alloc(cur_slot, cur_slot + h1_k2, cell_timers, to_harq_id(1), ul_harq_mode::mode_a, true);
    }

    const bool in_first_win = i >= pdcch_idx + k2 + 1 and i <= retx_idx;
    ASSERT_EQ(drx.is_pdcch_enabled(), on_dur.contains(i) or in_first_win or h0_win.contains(i) or h1_win.contains(i))
        << fmt::format(
               "Failed window detection at slot_mod={}, on_dur={}, h0_win={}, h1_win={}", i, on_dur, h0_win, h1_win);
  }
}

class ue_drx_controller_retx_dl_test : public base_ue_drx_controller_test, public testing::Test
{
protected:
  ue_drx_controller_retx_dl_test() :
    base_ue_drx_controller_test(drx_config{msec{80}, msec{20}, msec{20}, msec{0}, 20, 0})
  {
  }
};

TEST_F(ue_drx_controller_retx_dl_test,
       when_pdcch_sent_and_dl_harq_nack_received_then_on_duration_extended_by_retx_timer_dl)
{
  next_slot = slot_point{to_numerology_value(scs), 0};

  static constexpr unsigned k0 = 0;
  static constexpr unsigned k1 = 4;

  // Make sure drx-RetransmissionTimerDL stops after drx-onDurationTimer.
  const unsigned pucch_idx = test_rng::uniform_int<unsigned>(offset_slot + on_dur_slots - drx_cfg->retx_timer_dl + 1,
                                                             offset_slot + on_dur_slots - 1);
  const unsigned pdcch_idx = pucch_idx - (k0 + k1);
  ASSERT_TRUE(pdcch_idx > offset_slot);
  // drx-RetransmissionTimerDL covers the PDCCHs of the retx_timer_dl slots after the PUCCH.
  const unsigned active_end = pucch_idx + 1 + drx_cfg->retx_timer_dl;

  for (unsigned i = 0; i != period_slots; ++i) {
    tick();

    if (i == pdcch_idx) {
      drx.on_new_dl_pdcch_alloc(cur_slot, cell_timers, to_harq_id(0), true);
    }

    if (i == pucch_idx) {
      drx.on_dl_harq_nack(cur_slot, cell_timers, to_harq_id(0));
    }

    bool enabled = drx.is_pdcch_enabled();
    if (i < offset_slot) {
      ASSERT_FALSE(enabled);
    } else if (i < active_end) {
      ASSERT_TRUE(enabled) << fmt::format(
          "Failed active window detection at slot_mod={}, window=[{},{})", i, offset_slot, active_end);
    } else {
      ASSERT_FALSE(enabled) << fmt::format(
          "Failed inactive window detection at slot_mod={}, window=[{},{})", i, offset_slot, active_end);
    }
  }
}

TEST_F(ue_drx_controller_retx_dl_test,
       when_pdcch_sent_and_dl_harq_nack_not_received_then_on_duration_is_not_extended_by_retx_timer_dl)
{
  next_slot = slot_point{to_numerology_value(scs), 0};

  static constexpr unsigned k0 = 0;
  static constexpr unsigned k1 = 4;

  // Make sure drx-RetransmissionTimerDL stops after drx-onDurationTimer.
  const unsigned pucch_idx = test_rng::uniform_int<unsigned>(offset_slot + on_dur_slots - drx_cfg->retx_timer_dl + 1,
                                                             offset_slot + on_dur_slots - 1);
  const unsigned pdcch_idx = pucch_idx - (k0 + k1);
  ASSERT_TRUE(pdcch_idx > offset_slot);
  const unsigned active_end = offset_slot + on_dur_slots;

  for (unsigned i = 0; i != period_slots; ++i) {
    tick();

    if (i == pdcch_idx) {
      drx.on_new_dl_pdcch_alloc(cur_slot, cell_timers, to_harq_id(0), true);
    }

    bool enabled = drx.is_pdcch_enabled();
    if (i < offset_slot) {
      ASSERT_FALSE(enabled);
    } else if (i < active_end) {
      ASSERT_TRUE(enabled) << fmt::format(
          "Failed active window detection at slot_mod={}, window=[{},{})", i, offset_slot, active_end);
    } else {
      ASSERT_FALSE(enabled) << fmt::format(
          "Failed inactive window detection at slot_mod={}, window=[{},{})", i, offset_slot, active_end);
    }
  }
}

TEST_F(ue_drx_controller_retx_dl_test, when_harq_process_is_granted_again_then_its_retx_timer_dl_stops)
{
  next_slot = slot_point{to_numerology_value(scs), 0};

  // The NACK starts a timer that outlives drx-onDurationTimer, and the retransmission grant stops it.
  const unsigned           pucch_idx = offset_slot + on_dur_slots - 2;
  const unsigned           retx_idx  = pucch_idx + 1;
  const interval<unsigned> on_dur{offset_slot, offset_slot + on_dur_slots};
  ASSERT_GT(pucch_idx + 1 + drx_cfg->retx_timer_dl, on_dur.stop());

  for (unsigned i = 0; i != period_slots; ++i) {
    tick();

    if (i == pucch_idx) {
      drx.on_dl_harq_nack(cur_slot, cell_timers, to_harq_id(0));
    }
    if (i == retx_idx) {
      drx.on_new_dl_pdcch_alloc(cur_slot, cell_timers, to_harq_id(0), false);
    }

    ASSERT_EQ(drx.is_pdcch_enabled(), on_dur.contains(i))
        << fmt::format("Failed window detection at slot_mod={}, on_dur={}", i, on_dur);
  }
}

TEST_F(ue_drx_controller_retx_dl_test, when_another_cell_grants_the_same_harq_id_then_the_retx_timer_dl_keeps_running)
{
  next_slot = slot_point{to_numerology_value(scs), 0};

  // A HARQ process ID is only unique within a serving cell.
  ue_drx_retx_timers scell_timers;
  scells.push_back(&scell_timers);

  const unsigned           pucch_idx = offset_slot + on_dur_slots - 2;
  const interval<unsigned> on_dur{offset_slot, offset_slot + on_dur_slots};
  const interval<unsigned> pcell_win{pucch_idx + 1, pucch_idx + 1 + drx_cfg->retx_timer_dl};

  for (unsigned i = 0; i != period_slots; ++i) {
    tick();

    if (i == pucch_idx) {
      drx.on_dl_harq_nack(cur_slot, cell_timers, to_harq_id(0));
    }
    if (i == pucch_idx + 1) {
      drx.on_new_dl_pdcch_alloc(cur_slot, scell_timers, to_harq_id(0), true);
    }

    ASSERT_EQ(drx.is_pdcch_enabled(), on_dur.contains(i) or pcell_win.contains(i))
        << fmt::format("Failed window detection at slot_mod={}, on_dur={}, pcell_win={}", i, on_dur, pcell_win);
  }
}

TEST(drx_retx_timer_list_test, full_queue_drops_the_stopped_timers_only)
{
  OCUDU_TEST_REQUIREMENTS("MVP-FUNC-SVCS-16-6");

  drx_retx_timer_list timers;
  const slot_point    sl0{to_numerology_value(subcarrier_spacing::kHz30), 0};

  // A front timer that has not started yet keeps every later window in the queue.
  timers.start(to_harq_id(1), sl0 + 300, 1);
  for (unsigned h = 2; h != MAX_NOF_HARQS; ++h) {
    timers.start(to_harq_id(h), sl0 + 700, 10);
  }

  for (unsigned i = 0; i != 800; ++i) {
    const bool expected = i == 300 or i == 579 or (i >= 700 and i < 710);
    ASSERT_EQ(timers.update(sl0 + i), expected) << fmt::format("slot {}", i);
    // Each restart of process 0 leaves a stopped window behind the front, so the queue fills and is compacted on
    // every restart. There are more restarts than the 8-bit start count holds.
    if (i < 280) {
      timers.start(to_harq_id(0), sl0 + 300 + i, 1);
    }
  }
}

TEST(drx_retx_timer_list_test, update_matches_a_scan_of_every_timer)
{
  OCUDU_TEST_REQUIREMENTS("MVP-FUNC-SVCS-16-6");

  // Reference: every timer as a [start, end) window, scanned at each slot.
  struct window {
    bool       pending = false;
    slot_point start;
    slot_point end;
  };
  std::array<window, MAX_NOF_HARQS> ref;
  drx_retx_timer_list               timers;

  slot_point sl = test_helper::generate_random_slot_point(subcarrier_spacing::kHz30);
  for (unsigned i = 0; i != 20000; ++i, ++sl) {
    bool ref_running = false;
    for (window& w : ref) {
      w.pending   = w.pending and sl < w.end;
      ref_running = ref_running or (w.pending and sl >= w.start);
    }
    ASSERT_EQ(timers.update(sl), ref_running) << fmt::format("slot {}", sl);

    // Grants and NACKs of the slot. A NACK may start its timer at a slot that is already reached.
    for (unsigned n = test_rng::uniform_int<unsigned>(0, 3); n != 0; --n) {
      const harq_id_t h = to_harq_id(test_rng::uniform_int<unsigned>(0, MAX_NOF_HARQS - 1));
      switch (test_rng::uniform_int<unsigned>(0, 9)) {
        case 0:
          timers.stop(h);
          ref[h].pending = false;
          break;
        case 1:
          if (test_rng::uniform_int<unsigned>(0, 49) == 0) {
            timers.reset();
            ref = {};
          }
          break;
        default: {
          const slot_point start    = sl - 3 + test_rng::uniform_int<unsigned>(0, 30);
          const unsigned   duration = test_rng::uniform_int<unsigned>(1, 20);
          timers.start(h, start, duration);
          ref[h] = {true, start, start + duration};
        }
      }
    }
  }
}
