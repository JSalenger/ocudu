// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/ran/dmrs/dmrs.h"
#include "ocudu/ran/pci.h"
#include "ocudu/ran/prach/rach_config_common.h"
#include "ocudu/ran/ssb/ssb_configuration.h"
#include "ocudu/ran/tdd/tdd_ul_dl_config.h"
#include <any>

namespace ocudu {
namespace fapi {

/// Encodes the carrier configuration.
struct carrier_config {
  uint16_t            dl_bandwidth;
  uint32_t            dl_f_ref_arfcn;
  uint16_t            dl_grid_size;
  uint16_t            num_tx_ant;
  uint16_t            ul_bandwidth;
  uint32_t            ul_f_ref_arfcn;
  uint16_t            ul_grid_size;
  uint16_t            num_rx_ant;
  dmrs_typeA_position dmrs_typeA_pos;
};

/// FAPI cell configuration.
struct cell_configuration {
  /// Common subcarrier spacing of the cell.
  subcarrier_spacing scs_common;
  /// Cyclic prefix of the cell.
  cyclic_prefix cp;
  /// Physical cell identifier.
  pci_t pci;
  /// Duplex mode of the cell.
  duplex_mode duplex;
  /// Carrier configuration.
  carrier_config carrier_cfg;
  /// PRACH configuration.
  rach_config_common prach_cfg;
  /// SS/PBCH block configuration.
  ssb_configuration ssb_cfg;
  /// TDD UL/DL pattern, if the cell uses TDD.
  std::optional<tdd_ul_dl_config_common> tdd_ul_dl_cfg_common;
  /// Vendor specific configuration.
  std::any vendor_cfg;
};

} // namespace fapi
} // namespace ocudu
