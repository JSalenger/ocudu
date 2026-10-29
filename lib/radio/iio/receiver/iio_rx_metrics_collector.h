// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "../helpers/iio_metrics_helpers.h"
#include "ocudu/gateways/baseband/baseband_gateway_timestamp.h"
#include "ocudu/ocudulog/ocudulog.h"
#include "ocudu/support/math/stats.h"
#include <chrono>

namespace ocudu {

class iio_fpga_time_reader;

/// \brief Collects the receive stream timing metrics and reports them periodically through the logger.
///
/// Timing metrics are in samples unless stated otherwise. "FPGA time" is the live value of the timestamping sample
/// counter, which is only available with the libiio 'local' backend. All methods return immediately when the metrics
/// are disabled. The methods must be called from the receive thread only.
class iio_rx_metrics_collector
{
public:
  /// Creates a collector that is active if \c enabled_ is true.
  iio_rx_metrics_collector(bool enabled_, const iio_fpga_time_reader& time_reader_, ocudulog::basic_logger& logger_) :
    enabled(enabled_), time_reader(time_reader_), logger(logger_)
  {
  }

  /// Creates a measurer of the time spent acquiring a DMA block.
  iio_time_execution_measurer create_time_execution_measurer() const { return iio_time_execution_measurer(enabled); }

  /// Records the acquisition of a DMA block that took \c duration.
  void on_block_acquired(std::chrono::nanoseconds duration);

  /// \brief Records the staleness of the samples handed to the lower PHY and reports the metrics periodically.
  /// \param[in] next_ts     FPGA timestamp following the last delivered sample.
  /// \param[in] block_phase_ Position, in samples, of the delivered buffer start within the baseband slot grid.
  void on_samples_delivered(baseband_gateway_timestamp next_ts, unsigned block_phase_);

  /// Records an overflow notification.
  void on_overflow();

  /// Records a change of the packet header position to \c header_offset_ samples from the beginning of the DMA block.
  void on_realignment(unsigned header_offset_);

private:
  /// Set to true to collect and report the metrics.
  const bool enabled;
  /// Reader of the FPGA time.
  const iio_fpga_time_reader& time_reader;
  /// Logger.
  ocudulog::basic_logger& logger;
  /// Number of DMA blocks acquired.
  unsigned nof_blocks = 0;
  /// Number of overflow notifications (timestamp gaps, header parse failures and DMA overflow flags).
  unsigned nof_overflows = 0;
  /// Number of changes of the packet header position within the DMA blocks.
  unsigned nof_realignments = 0;
  /// Current packet header position within the DMA blocks, kept across reporting periods.
  unsigned header_offset = 0;
  /// Position, in samples, of the last delivered buffer start within the baseband slot grid (zero when aligned).
  unsigned block_phase = 0;
  /// Number of measurements without a valid FPGA time.
  unsigned nof_missing_fpga_time = 0;
  /// Duration of a block acquisition (i.e., buffer refill or next block dequeue), in microseconds.
  sample_statistics<int64_t> acquire_us;
  /// FPGA time minus the timestamp following the last delivered sample.
  sample_statistics<int64_t> staleness;
};

} // namespace ocudu
