// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include <cmath>
#include <cstdint>

namespace ocudu {

/// Converts a time in samples to nanoseconds, the unit of the SoapySDR timestamps.
inline long long soapy_samples_to_ns(uint64_t nof_samples, double srate_Hz)
{
  return std::llround(static_cast<double>(nof_samples) * 1e9 / srate_Hz);
}

/// Converts a time in nanoseconds to samples.
inline uint64_t soapy_ns_to_samples(long long time_ns, double srate_Hz)
{
  if (time_ns <= 0) {
    return 0;
  }
  return static_cast<uint64_t>(std::llround(static_cast<double>(time_ns) * srate_Hz / 1e9));
}

} // namespace ocudu
