// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include <chrono>
#include <cstdint>

namespace ocudu {

/// Seconds between 1900-01-01 00:00:00 and the Unix epoch.
constexpr int64_t SECONDS_1900_TO_UNIX_EPOCH = 2208988800;

/// Largest value of \c timeInfoUTC, a 39-bit integer, as per TS 38.331, Section 6.3.1.
constexpr uint64_t MAX_SIB9_TIME_INFO_UTC = 549755813887;

/// Converts a wall-clock time to the \c timeInfoUTC of SIB9: the number of 10 ms units since 1900-01-01 00:00:00 UTC, as
/// per TS 38.331, Section 6.3.1. The time is rounded down to a multiple of 10 ms, the duration of a radio frame.
inline uint64_t to_sib9_time_info_utc(std::chrono::system_clock::time_point tp)
{
  const auto since_unix = std::chrono::duration_cast<std::chrono::milliseconds>(tp.time_since_epoch()).count();
  const int64_t since_1900_ms = since_unix + SECONDS_1900_TO_UNIX_EPOCH * 1000;
  if (since_1900_ms < 0) {
    return 0;
  }
  return static_cast<uint64_t>(since_1900_ms / 10);
}

} // namespace ocudu
