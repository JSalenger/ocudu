// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/ran/s_nssai.h"
#include <cstdint>

namespace ocudu {

struct aggregate_maximum_bit_rate_t {
  uint64_t dl = 0;
  uint64_t ul = 0;
};

/// Maximum bit rate of all non-GBR flows of a UE in one network slice (TS 38.413, UE Slice Maximum Bit
/// Rate List).
struct ue_slice_max_bit_rate_t {
  s_nssai_t s_nssai;
  uint64_t  dl = 0;
  uint64_t  ul = 0;
};

} // namespace ocudu
