// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "iio_tx_metrics_collector.h"
#include "../iio_constants.h"
#include "../iio_fpga_time_reader.h"

using namespace ocudu;

void iio_tx_metrics_collector::on_block_pushed(baseband_gateway_timestamp block_start_ts)
{
  if (!enabled) {
    return;
  }

  std::optional<uint64_t> fpga_time = time_reader.get_fpga_time();
  if (!fpga_time) {
    ++nof_missing_fpga_time;
    return;
  }

  auto margin = static_cast<int64_t>(block_start_ts - *fpga_time);
  push_margin.update(margin);
  if (margin < static_cast<int64_t>(iio_fpga_tx_latency_samples)) {
    ++nof_late_pushes;
  }
  // Pushing a block beyond the last FPGA slot may overwrite a packet that has not been transmitted yet.
  if (margin >= static_cast<int64_t>((iio_fpga_tx_nof_slots - 1) * block_size)) {
    ++nof_far_ahead_pushes;
  }
}

void iio_tx_metrics_collector::on_block_acquired(std::chrono::nanoseconds duration)
{
  if (!enabled) {
    return;
  }

  acquisition_time_us.update(std::chrono::duration_cast<std::chrono::microseconds>(duration).count());
  ++nof_blocks;

  if (nof_blocks < iio_metrics_report_period_blocks) {
    return;
  }

  logger.info("[IIO] TX metrics: blocks={} late_flags={} late_pushes={} far_ahead_pushes={} missing_fpga_time={} "
              "acquire_us=[{}] push_margin_samples=[{}]",
              nof_blocks,
              nof_late_flags,
              nof_late_pushes,
              nof_far_ahead_pushes,
              nof_missing_fpga_time,
              iio_metric_summary(acquisition_time_us),
              iio_metric_summary(push_margin));

  nof_blocks            = 0;
  nof_late_flags        = 0;
  nof_late_pushes       = 0;
  nof_far_ahead_pushes  = 0;
  nof_missing_fpga_time = 0;
  acquisition_time_us.reset();
  push_margin.reset();
}

void iio_tx_metrics_collector::on_late_flag()
{
  if (!enabled) {
    return;
  }
  ++nof_late_flags;
}
