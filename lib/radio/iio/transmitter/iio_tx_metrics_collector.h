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

/// \brief Collects the transmit stream timing metrics and reports them periodically through the logger.
///
/// Timing metrics are in samples unless stated otherwise. All methods return immediately when the metrics are disabled.
/// The methods must be called from the transmit thread only.
class iio_tx_metrics_collector
{
public:
  /// Parameters to create a transmit metrics collector.
  struct collector_description {
    /// Metrics collection flag (\c true to collect and report the metrics).
    bool enabled = false;
    /// Number of payload samples per DMA block.
    unsigned block_size = 0;
  };

  /// Dependencies of a transmit metrics collector.
  struct collector_dependencies {
    /// Reader of the FPGA time.
    const iio_fpga_time_reader& time_reader;
    /// Logger.
    ocudulog::basic_logger& logger;
  };

  iio_tx_metrics_collector(collector_description description, collector_dependencies dependencies) :
    enabled(description.enabled),
    block_size(description.block_size),
    time_reader(dependencies.time_reader),
    logger(dependencies.logger)
  {
  }

  /// Creates a measurer of the time spent acquiring a DMA block.
  [[nodiscard]] iio_time_execution_measurer create_time_execution_measurer() const
  {
    return iio_time_execution_measurer(enabled);
  }

  /// \brief Records how far ahead of the FPGA time a DMA block is pushed.
  ///
  /// The margin refers to the packet header timestamp, which the FPGA uses to detect late packets.
  /// \param[in] block_start_ts FPGA timestamp of the first sample of the pushed block, zero-padding included.
  /// \note Call it right before handing the block to libiio, which may then block waiting for a free block.
  void on_block_pushed(baseband_gateway_timestamp block_start_ts);

  /// Records the acquisition of a DMA block that took \c duration and reports the metrics periodically.
  void on_block_acquired(std::chrono::nanoseconds duration);

  /// Records a late flag read from the FPGA.
  void on_late_flag();

private:
  /// Metrics collection flag (\c true to collect and report the metrics).
  const bool enabled;
  /// Number of payload samples per DMA block.
  const unsigned block_size;
  /// Reader of the FPGA time.
  const iio_fpga_time_reader& time_reader;
  /// Logger.
  ocudulog::basic_logger& logger;
  /// Number of DMA blocks acquired.
  unsigned nof_blocks = 0;
  /// Number of late flags read from the FPGA.
  unsigned nof_late_flags = 0;
  /// Number of blocks pushed with a margin below the FPGA transmit latency (i.e., certainly late).
  unsigned nof_late_pushes = 0;
  /// Number of blocks pushed so far ahead that the FPGA packet ring may overflow.
  unsigned nof_far_ahead_pushes = 0;
  /// Number of measurements without a valid FPGA time.
  unsigned nof_missing_fpga_time = 0;
  /// Duration of a block acquisition (i.e., push of the previous block and dequeue of the next one), in microseconds.
  sample_statistics<int64_t> acquisition_time_us;
  /// Packet header timestamp of a block, zero-padding included, minus the FPGA time, measured when the block is pushed.
  sample_statistics<int64_t> push_margin;
};

} // namespace ocudu
