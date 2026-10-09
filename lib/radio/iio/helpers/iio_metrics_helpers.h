// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/support/math/stats.h"
#include "fmt/format.h"
#include <chrono>
#include <cstdint>

namespace ocudu {

/// Number of DMA blocks between consecutive streaming metrics reports.
constexpr unsigned iio_metrics_report_period_blocks = 1000;

/// Helper class measuring execution time if metrics are enabled.
class iio_time_execution_measurer
{
public:
  /// The constructor starts measuring execution time of a code-block if metrics are enabled, or does nothing otherwise.
  explicit iio_time_execution_measurer(bool is_enabled_) : is_enabled(is_enabled_)
  {
    if (is_enabled) {
      start_tp = std::chrono::steady_clock::now();
    }
  }

  /// Calculates and returns the execution time of a code-block if metrics are enabled, or does nothing otherwise.
  std::chrono::nanoseconds stop() const
  {
    if (is_enabled) {
      return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start_tp);
    }
    return {};
  }

private:
  /// The measurer measures the execution time if the flag is set to true, otherwise no operation is performed.
  const bool is_enabled;
  /// Time point marking the start of a new measurement.
  std::chrono::steady_clock::time_point start_tp = {};
};

/// \brief Summary of the sample statistics of a metric, for formatting its minimum, mean and maximum.
///
/// It holds a copy of the values because the logger formats its arguments asynchronously, after the collector has
/// reset the statistics for the next reporting period.
struct iio_metric_summary {
  explicit iio_metric_summary(const sample_statistics<int64_t>& stats) :
    nof_observations(stats.get_nof_observations()), min(stats.get_min()), mean(stats.get_mean()), max(stats.get_max())
  {
  }

  /// Number of observations.
  size_t nof_observations;
  /// Minimum observed value.
  int64_t min;
  /// Mean of the observed values.
  float mean;
  /// Maximum observed value.
  int64_t max;
};

} // namespace ocudu

namespace fmt {

/// FMT formatter for the summary of a metric.
template <>
struct formatter<ocudu::iio_metric_summary> {
  template <typename ParseContext>
  auto parse(ParseContext& ctx)
  {
    return ctx.begin();
  }

  template <typename FormatContext>
  auto format(const ocudu::iio_metric_summary& summary, FormatContext& ctx) const
  {
    if (summary.nof_observations == 0) {
      return format_to(ctx.out(), "n/a");
    }
    return format_to(ctx.out(), "min={} avg={:.1f} max={}", summary.min, summary.mean, summary.max);
  }
};

} // namespace fmt
