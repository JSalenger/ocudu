// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/gateways/baseband/baseband_gateway_timestamp.h"
#include <atomic>

namespace ocudu {

/// \brief Offset between the FPGA sample counter and the baseband timeline seen by the lower PHY.
///
/// The lower PHY derives the transmit timeline from the end timestamp of the last received buffer, which advances in
/// whole receive DMA blocks. When the block boundaries are not aligned with the lower PHY slot grid (the timestamps
/// that are multiples of the block size), the transmission of each slot is delayed by up to one block, depending on the
/// random phase of the receive DMA at start. Shifting the baseband timeline by that phase aligns the block boundaries
/// with the slot grid. The receive stream sets the offset at start and the transmit stream applies it to the packet
/// timestamps, so that the FPGA keeps working in its own time.
class iio_timeline
{
public:
  iio_timeline()  = default;
  ~iio_timeline() = default;

  // The offset is shared by the receive and transmit streams: the timeline is neither copyable nor movable.
  iio_timeline(const iio_timeline&)            = delete;
  iio_timeline& operator=(const iio_timeline&) = delete;
  iio_timeline(iio_timeline&&)                 = delete;
  iio_timeline& operator=(iio_timeline&&)      = delete;

  /// Sets the offset, in samples, subtracted from the FPGA time to obtain the baseband time.
  void set_offset(baseband_gateway_timestamp offset_) { offset.store(offset_, std::memory_order_release); }

  /// Returns the offset in samples.
  [[nodiscard]] baseband_gateway_timestamp get_offset() const { return offset.load(std::memory_order_acquire); }

  /// Converts an FPGA timestamp into a baseband timestamp.
  [[nodiscard]] baseband_gateway_timestamp to_baseband(baseband_gateway_timestamp fpga_ts) const
  {
    return fpga_ts - get_offset();
  }

  /// Converts a baseband timestamp into an FPGA timestamp.
  [[nodiscard]] baseband_gateway_timestamp to_fpga(baseband_gateway_timestamp baseband_ts) const
  {
    return baseband_ts + get_offset();
  }

private:
  /// Offset in samples.
  std::atomic<baseband_gateway_timestamp> offset{0};
};

} // namespace ocudu
