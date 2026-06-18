// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include <cstddef>

namespace ocudu {

/// [Implementation defined] Number of supported transmit and receive streams.
constexpr size_t iio_nof_streams_supported = 1;

/// [Implementation defined] Number of supported channels per transmit or receive stream. Only SISO is supported.
constexpr size_t iio_nof_stream_channels_supported = 1;

} // namespace ocudu
