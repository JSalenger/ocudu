// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/adt/to_array.h"
#include <array>
#include <cstddef>
#include <cstdint>

namespace ocudu {

/// [Implementation-defined] Number of supported transmit and receive streams.
constexpr size_t iio_nof_streams_supported = 1;

/// [Implementation-defined] Number of supported channels per transmit or receive stream. Only SISO is supported.
constexpr size_t iio_nof_stream_channels_supported = 1;

/// \brief Total length in samples of the metadata header that prefixes every packet.
///
/// The header comprises six sync words and two words carrying the 64-bit timestamp.
constexpr unsigned iio_header_length = 8u;

/// Six 32-bit sync words used by the FPGA implementation to mark the start of a packet.
constexpr auto iio_header_words =
    to_array<uint32_t>({0xbbbbaaaa, 0xddddcccc, 0xffffeeee, 0xabcddcba, 0xfedccdef, 0xdfcbaefd});

static_assert(iio_header_words.size() + 2 == iio_header_length,
              "The packet header must hold the sync words followed by two timestamp words");

/// \brief Fixed latency, in samples, of the zynq_timestamping DAC scheduler.
///
/// A transmit packet must reach the head of the FPGA queue at least this many samples before its timestamp; otherwise
/// it is (partially) dropped as late.
constexpr unsigned iio_fpga_tx_latency_samples = 4;

/// Number of packet slots in the zynq_timestamping DAC circular buffer. The FPGA does not protect it against overruns.
constexpr unsigned iio_fpga_tx_nof_slots = 8;

/// \brief [Implementation-defined] Number of kernel DMA blocks passed to \c iio_buffer_create_stream.
///
/// TODO: make configurable via \c device_args?
constexpr size_t iio_stream_nof_blocks = 8;

} // namespace ocudu
