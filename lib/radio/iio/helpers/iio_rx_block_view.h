// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/adt/complex.h"
#include "ocudu/adt/span.h"

namespace ocudu {

/// \brief View over the payload samples of a received DMA block, in time order.
///
/// The packet header embedded in the block splits the payload in two segments that are contiguous in time.
struct iio_rx_block_view {
  /// Samples preceding the header, or all the samples if they are contiguous.
  span<ci16_t> first;
  /// Samples following the header. It may be empty.
  span<ci16_t> second;
};

} // namespace ocudu
