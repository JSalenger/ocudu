// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "iio_rx_metrics_collector.h"
#include "../iio_fpga_time_reader.h"

using namespace ocudu;

void iio_rx_metrics_collector::on_block_acquired(std::chrono::nanoseconds duration)
{
  if (!enabled) {
    return;
  }
  acquire_us.update(std::chrono::duration_cast<std::chrono::microseconds>(duration).count());
  ++nof_blocks;
}

void iio_rx_metrics_collector::on_samples_delivered(baseband_gateway_timestamp next_ts, unsigned block_phase_)
{
  if (!enabled) {
    return;
  }

  block_phase = block_phase_;

  if (std::optional<uint64_t> fpga_time = time_reader.get_fpga_time()) {
    staleness.update(static_cast<int64_t>(*fpga_time - next_ts));
  } else {
    ++nof_missing_fpga_time;
  }

  if (nof_blocks < iio_metrics_report_period_blocks) {
    return;
  }

  logger.info("[IIO] RX metrics: blocks={} overflows={} realignments={} header_offset={} rx_phase={} "
              "missing_fpga_time={} acquire_us=[{}] staleness_samples=[{}]",
              nof_blocks,
              nof_overflows,
              nof_realignments,
              header_offset,
              block_phase,
              nof_missing_fpga_time,
              iio_metric_summary{acquire_us},
              iio_metric_summary{staleness});

  nof_blocks            = 0;
  nof_overflows         = 0;
  nof_realignments      = 0;
  nof_missing_fpga_time = 0;
  acquire_us.reset();
  staleness.reset();
}

void iio_rx_metrics_collector::on_overflow()
{
  if (!enabled) {
    return;
  }
  ++nof_overflows;
}

void iio_rx_metrics_collector::on_realignment(unsigned header_offset_)
{
  if (!enabled) {
    return;
  }
  ++nof_realignments;
  header_offset = header_offset_;
}
