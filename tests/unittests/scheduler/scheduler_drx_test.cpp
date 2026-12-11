// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Verifies that the scheduler sends a UE with DRX a PDCCH only in its Active Time, and retransmits each HARQ
/// process inside its drx-RetransmissionTimer window, as per TS 38.321, Section 5.7.

#include "test_utils/indication_generators.h"
#include "test_utils/result_test_helpers.h"
#include "test_utils/scheduler_test_simulator.h"
#include "tests/ocudu_test_requirements.h"
#include "tests/test_doubles/scheduler/cell_config_builder_profiles.h"
#include "tests/test_doubles/scheduler/scheduler_config_helper.h"
#include <array>
#include <gtest/gtest.h>

using namespace ocudu;

namespace {

struct drx_test_params {
  unsigned koffset_ms;
  unsigned k_mac_ms;
  /// Whether the UE stays in fallback mode, so that the fallback scheduler serves it.
  bool fallback;
  /// Whether every UL HARQ process is in HARQ mode B.
  bool ul_mode_b;
};

void PrintTo(const drx_test_params& value, ::std::ostream* os)
{
  *os << fmt::format("koffset={} k_mac={} fallback={} ul_mode_b={}",
                     value.koffset_ms,
                     value.k_mac_ms,
                     value.fallback,
                     value.ul_mode_b);
}

/// drx-LongCycle, drx-onDurationTimer and drx-RetransmissionTimerDL/UL. drx-InactivityTimer is 0, so that only the
/// on-duration and the retransmission timers make the Active Time.
constexpr unsigned cycle_slots = 80;
constexpr unsigned on_slots    = 2;
constexpr unsigned retx_slots  = 8;

class scheduler_drx_test : public scheduler_test_simulator, public ::testing::TestWithParam<drx_test_params>
{
protected:
  scheduler_drx_test() :
    scheduler_test_simulator(
        scheduler_test_sim_config{.ntn_cs_koffset = std::chrono::milliseconds{GetParam().koffset_ms}})
  {
    auto cell_req = sched_config_helper::make_default_sched_cell_configuration_request(
        cell_config_builder_profiles::create(duplex_mode::FDD));
    if (GetParam().koffset_ms != 0 or GetParam().k_mac_ms != 0) {
      cell_req.ran.ntn_params.emplace();
      cell_req.ran.ntn_params->ntn_cfg.cell_specific_koffset = std::chrono::milliseconds{GetParam().koffset_ms};
      if (GetParam().k_mac_ms != 0) {
        cell_req.ran.ntn_params->ntn_cfg.k_mac = std::chrono::milliseconds{GetParam().k_mac_ms};
      }
      cell_req.ran.ntn_params->ul_harq_mode_b = GetParam().ul_mode_b;
    }
    add_cell(cell_req);

    auto ue_cfg               = sched_config_helper::create_default_sched_ue_creation_request(cell_req.ran, {drb_lcid});
    ue_cfg.ue_index           = ue_idx;
    ue_cfg.crnti              = ue_rnti;
    ue_cfg.starts_in_fallback = GetParam().fallback;
    ue_cfg.cfg.drx_cfg        = drx_config{std::chrono::milliseconds{cycle_slots},
                                    std::chrono::milliseconds{0},
                                    std::chrono::milliseconds{on_slots},
                                    std::chrono::milliseconds{0},
                                    retx_slots,
                                    retx_slots};
    add_ue(ue_cfg, /*wait_notification=*/true);

    if (GetParam().ul_mode_b) {
      // The HARQ modes apply from a reconfiguration of the UE, as in the DU.
      (*ue_cfg.cfg.cells)[0].ded->rrm.pusch.harq_mode.reset();
      sched_ue_reconfiguration_message reconf;
      reconf.ue_index = ue_idx;
      reconf.crnti    = ue_rnti;
      reconf.cfg      = ue_cfg.cfg;
      sched->handle_ue_reconfiguration_request(reconf);
      run_slot();
      sched->handle_ue_config_applied(ue_idx);
      run_slot();
    }
  }

  lcid_t data_lcid() const { return GetParam().fallback ? LCID_SRB1 : drb_lcid; }

  /// UE-gNB delay of a PUSCH, on top of k2, in the slots of the gNB DL clock.
  unsigned ul_delay() const { return cell_cfg().ntn_cs_koffset + cell_cfg().ntn_k_mac_slots; }

  /// A drx-RetransmissionTimer window of one HARQ process: invalid when the timer is not running.
  struct retx_window {
    slot_point start;
    bool       retx_pending = false;

    bool is_running(slot_point sl) const { return start.valid() and sl >= start and sl < start + retx_slots; }
  };

  bool is_active_time(slot_point sl) const
  {
    if (sl.count() % cycle_slots < on_slots) {
      return true;
    }
    for (unsigned h = 0; h != MAX_NOF_HARQS; ++h) {
      if (dl_win[h].is_running(sl) or ul_win[h].is_running(sl)) {
        return true;
      }
    }
    return false;
  }

  /// Runs one slot, checks its PDCCHs against the Active Time of the UE, and sends the HARQ feedback of the slot.
  void step()
  {
    run_slot();
    const slot_point         sl  = last_result_slot();
    const sched_result_copy& res = *last_sched_result();

    // A window that closes with its retransmission still pending means the scheduler missed the window.
    for (unsigned h = 0; h != MAX_NOF_HARQS; ++h) {
      for (retx_window* w : {&dl_win[h], &ul_win[h]}) {
        if (w->start.valid() and sl >= w->start + retx_slots) {
          EXPECT_FALSE(w->retx_pending) << fmt::format("slot={}: h_id={} retransmitted outside its window", sl, h);
          *w = {};
        }
      }
    }

    const pdcch_dl_information* dl_pdcch = find_ue_dl_pdcch(ue_rnti);
    const pdcch_ul_information* ul_pdcch = find_ue_ul_pdcch(ue_rnti);
    if (dl_pdcch != nullptr or ul_pdcch != nullptr) {
      ASSERT_TRUE(is_active_time(sl)) << fmt::format("slot={}: PDCCH sent while the UE is not in Active Time", sl);
    }

    if (dl_pdcch != nullptr) {
      const dl_msg_alloc* pdsch = find_ue_pdsch(ue_rnti, res);
      ASSERT_NE(pdsch, nullptr);
      const unsigned h = pdsch->pdsch_cfg.harq_id;
      // "  2> if the PDCCH indicates a DL transmission: 3> stop the drx-RetransmissionTimerDL [...]"
      if (dl_win[h].retx_pending) {
        ++nof_dl_retxs;
      }
      if (dl_dtx_pending[h]) {
        ++nof_dl_dtx_retxs;
        dl_dtx_pending[h] = false;
      }
      dl_win[h] = {};
      dl_pending_ack.push_back(h);
    }

    if (ul_pdcch != nullptr) {
      const bool     is_f0_1 = ul_pdcch->dci.type() == dci_ul_rnti_config_type::c_rnti_f0_1;
      const unsigned h       = is_f0_1 ? ul_pdcch->dci.as_c_rnti_f0_1().harq_process_number
                                       : ul_pdcch->dci.as_c_rnti_f0_0().harq_process_number;
      const unsigned td_idx =
          is_f0_1 ? ul_pdcch->dci.as_c_rnti_f0_1().time_resource : ul_pdcch->dci.as_c_rnti_f0_0().time_resource;
      const auto td_list =
          cell_cfg().init_bwp.ul.td_mapper().pusch_td_resources(is_f0_1 ? dci_ul_format::f0_1 : dci_ul_format::f0_0);
      if (ul_win[h].retx_pending) {
        ++nof_ul_retxs;
      }
      // "  2> if the PDCCH indicates a UL transmission: 3> stop the drx-RetransmissionTimerUL [...]". A mode A process
      // starts it after the PUSCH; drx-HARQ-RTT-TimerUL is 0 and the PUSCH slot holds the UE-gNB RTT.
      ul_win[h] = {};
      if (not GetParam().ul_mode_b) {
        ul_win[h].start = sl + td_list[td_idx].k2 + ul_delay() + 1;
      }
    }

    // HARQ-ACK on PUCCH or PUSCH: the first report of a process is a NACK when nack_first_tx is set, or a DTX when
    // dtx_first_tx is set.
    uci_indication uci_ind;
    uci_ind.cell_index  = to_du_cell_index(0);
    uci_ind.slot_rx     = sl;
    const auto harq_ack = [this, sl]() {
      EXPECT_FALSE(dl_pending_ack.empty()) << fmt::format("slot={}: HARQ-ACK without a pending PDSCH", sl);
      if (dl_pending_ack.empty()) {
        return mac_harq_ack_report_status::ack;
      }
      const unsigned h    = dl_pending_ack.front();
      const bool     nack = nack_first_tx and not dl_nacked[h];
      const bool     dtx  = dtx_first_tx and not dl_nacked[h];
      dl_pending_ack.erase(dl_pending_ack.begin());
      dl_nacked[h] = nack or dtx;
      if (dtx) {
        // A UE that missed the PDCCH starts no drx-HARQ-RTT-TimerDL, so no window opens.
        dl_dtx_pending[h] = true;
        return mac_harq_ack_report_status::dtx;
      }
      if (nack) {
        // "3> start the drx-HARQ-RTT-TimerDL [...]" with drx-HARQ-RTT-TimerDL 0: the window opens after the UCI.
        dl_win[h].start        = sl + 1;
        dl_win[h].retx_pending = true;
      }
      return nack ? mac_harq_ack_report_status::nack : mac_harq_ack_report_status::ack;
    };
    for (const pucch_info& pucch : res.ul.pucchs) {
      if (pucch.crnti != ue_rnti or pucch.uci_bits.harq_ack_nof_bits == 0) {
        continue;
      }
      ASSERT_EQ(pucch.uci_bits.harq_ack_nof_bits, 1U) << "Tests keep one PDSCH per HARQ-ACK";
      uci_ind.ucis.push_back(test_helper::create_uci_indication_pdu(ue_idx, pucch, harq_ack()));
      break;
    }

    // CRC of the PUSCHs: the first transmission of a process fails when nack_first_tx is set.
    ul_crc_indication crc_ind;
    crc_ind.cell_index = to_du_cell_index(0);
    crc_ind.sl_rx      = sl;
    for (const ul_sched_info& pusch : res.ul.puschs) {
      if (pusch.pusch_cfg.rnti != ue_rnti) {
        continue;
      }
      if (pusch.uci.has_value()) {
        uci_indication::uci_pdu pdu = test_helper::create_uci_indication_pdu(ue_rnti, ue_idx, *pusch.uci);
        for (mac_harq_ack_report_status& ack : std::get<uci_indication::uci_pdu::uci_pusch_pdu>(pdu.pdu).harqs) {
          ack = harq_ack();
        }
        uci_ind.ucis.push_back(pdu);
      }
      const unsigned h  = pusch.pusch_cfg.harq_id;
      const bool     ko = nack_first_tx and pusch.pusch_cfg.new_data;
      if (ko) {
        ul_win[h].retx_pending = not GetParam().ul_mode_b;
      }
      ul_crc_pdu_indication crc = test_helper::create_crc_pdu_indication(pusch);
      crc.tb_crc_success        = not ko;
      crc_ind.crcs.push_back(crc);
    }

    if (not uci_ind.ucis.empty()) {
      sched->handle_uci_indication(uci_ind);
    }
    if (not crc_ind.crcs.empty()) {
      sched->handle_crc_indication(crc_ind);
    }
  }

  bool dl_idle() const
  {
    return dl_pending_ack.empty() and
           std::none_of(dl_dtx_pending.begin(), dl_dtx_pending.end(), [](bool p) { return p; }) and
           std::none_of(dl_win.begin(), dl_win.end(), [](const retx_window& w) { return w.retx_pending; });
  }

  const du_ue_index_t ue_idx   = to_du_ue_index(0);
  const rnti_t        ue_rnti  = to_rnti(0x4601);
  const lcid_t        drb_lcid = LCID_MIN_DRB;

  bool                                   nack_first_tx = true;
  bool                                   dtx_first_tx  = false;
  std::array<bool, MAX_NOF_HARQS>        dl_dtx_pending{};
  unsigned                               nof_dl_dtx_retxs = 0;
  std::array<retx_window, MAX_NOF_HARQS> dl_win{};
  std::array<retx_window, MAX_NOF_HARQS> ul_win{};
  std::array<bool, MAX_NOF_HARQS>        dl_nacked{};
  std::vector<unsigned>                  dl_pending_ack;
  unsigned                               nof_dl_retxs = 0;
  unsigned                               nof_ul_retxs = 0;
};

} // namespace

TEST_P(scheduler_drx_test, ul_retx_is_sent_inside_the_retx_window_and_no_pdcch_outside_active_time)
{
  OCUDU_TEST_REQUIREMENTS("MVP-FUNC-SVCS-16-6");

  // A small UL buffer per DRX cycle: one PUSCH, its CRC fails, and the retransmission has to fit the window.
  for (unsigned i = 0; i != 10 * cycle_slots and not ::testing::Test::HasFatalFailure(); ++i) {
    if (i % cycle_slots == 0) {
      push_bsr(ul_bsr_indication_message{to_du_cell_index(0),
                                         ue_idx,
                                         ue_rnti,
                                         bsr_format::SHORT_BSR,
                                         ul_bsr_lcg_report_list{ul_bsr_lcg_report{uint_to_lcg_id(0), 100}}});
    }
    step();
  }
  if (not GetParam().ul_mode_b) {
    ASSERT_GE(nof_ul_retxs, 5U) << "Too few UL retransmissions to verify the retx windows";
  }
}

TEST_P(scheduler_drx_test, dl_data_waits_for_active_time_between_a_ul_grant_and_its_pusch)
{
  OCUDU_TEST_REQUIREMENTS("MVP-FUNC-SVCS-16-6");

  // The UL grant does not keep the UE awake until its PUSCH: DL data arriving right after it waits for the next
  // window, which the per-slot check verifies.
  nack_first_tx       = false;
  unsigned nof_ul_dci = 0;
  for (unsigned i = 0; i != 10 * cycle_slots and not ::testing::Test::HasFatalFailure(); ++i) {
    if (i % cycle_slots == 0) {
      push_bsr(ul_bsr_indication_message{to_du_cell_index(0),
                                         ue_idx,
                                         ue_rnti,
                                         bsr_format::SHORT_BSR,
                                         ul_bsr_lcg_report_list{ul_bsr_lcg_report{uint_to_lcg_id(0), 100}}});
    }
    step();
    if (find_ue_ul_pdcch(ue_rnti) != nullptr) {
      ++nof_ul_dci;
      push_dl_buffer_state(dl_buffer_state_indication_message{ue_idx, data_lcid(), 100});
    }
  }
  ASSERT_GE(nof_ul_dci, 5U);
}

TEST_P(scheduler_drx_test, dl_retx_is_sent_inside_the_retx_window_and_no_pdcch_outside_active_time)
{
  OCUDU_TEST_REQUIREMENTS("MVP-FUNC-SVCS-16-6");

  // A small DL buffer whenever the previous one completed: one PDSCH, its HARQ-ACK is a NACK, and the retransmission
  // has to fit the window.
  for (unsigned i = 0; i != 10 * cycle_slots and not ::testing::Test::HasFatalFailure(); ++i) {
    if (dl_idle()) {
      push_dl_buffer_state(dl_buffer_state_indication_message{ue_idx, data_lcid(), 100});
    }
    step();
  }
  ASSERT_GE(nof_dl_retxs, 5U) << "Too few DL retransmissions to verify the retx windows";
}

TEST_P(scheduler_drx_test, dl_retx_after_dtx_waits_for_active_time)
{
  OCUDU_TEST_REQUIREMENTS("MVP-FUNC-SVCS-16-6");

  // The first HARQ-ACK of each PDSCH is a DTX. It opens no retx window, so the retransmission waits for the next
  // drx-onDurationTimer, which the per-slot check verifies.
  nack_first_tx = false;
  dtx_first_tx  = true;
  for (unsigned i = 0; i != 20 * cycle_slots and not ::testing::Test::HasFatalFailure(); ++i) {
    if (dl_idle()) {
      push_dl_buffer_state(dl_buffer_state_indication_message{ue_idx, data_lcid(), 100});
    }
    step();
  }
  ASSERT_GE(nof_dl_dtx_retxs, 5U) << "Too few DL retransmissions after a DTX";
}

// A terrestrial cell, a LEO Koffset, and a Koffset with k_mac, served by the main and by the fallback scheduler, and
// every UL HARQ process in mode B.
INSTANTIATE_TEST_SUITE_P(scheduler_drx_test,
                         scheduler_drx_test,
                         ::testing::Values(drx_test_params{0, 0, false, false},
                                           drx_test_params{16, 0, false, false},
                                           drx_test_params{16, 19, false, false},
                                           drx_test_params{0, 0, true, false},
                                           drx_test_params{16, 19, true, false},
                                           drx_test_params{16, 0, false, true},
                                           drx_test_params{16, 19, false, true}));
