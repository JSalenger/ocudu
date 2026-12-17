// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "srs.h"
#include <gtest/gtest.h>

using namespace ocudu;
using namespace fapi_adaptor;

TEST(fapi_to_phy_srs_pdu_test, start_symbol_and_number_of_symbols_come_from_the_ofdm_symbols)
{
  static constexpr unsigned sector_id       = 0;
  static constexpr unsigned nof_rx_antennas = 1;
  static constexpr unsigned ntn_k_mac_slots = 0;

  ofdm_symbol_range symbols = {12, 14};
  slot_point        slot    = {subcarrier_spacing::kHz30, 0, 3};
  fapi::ul_srs_pdu fapi_pdu = {.num_ant_ports = srs_resource_configuration::one_two_four_enum::one, .symbols = symbols};
  uplink_pdu_slot_repository::srs_pdu pdu;

  convert_srs_fapi_to_phy(pdu, fapi_pdu, sector_id, nof_rx_antennas, slot, ntn_k_mac_slots);

  EXPECT_EQ(symbols.start(), pdu.config.resource.start_symbol.value());
  EXPECT_EQ(symbols.length(), static_cast<unsigned>(pdu.config.resource.nof_symbols));
}
