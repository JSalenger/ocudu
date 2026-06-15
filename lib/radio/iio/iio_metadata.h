// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include <array>
#include <cstdint>

namespace ocudu {

/// \brief Total length in samples of the metadata header that prefixes every packet.
///
/// The header comprises six sync words and two words carrying the 64-bit timestamp.
inline constexpr unsigned IIO_HEADER_LENGTH = 8;

/// Six 32-bit sync words used by the FPGA implementation to mark the start of a packet.
inline constexpr std::array<uint32_t, 6> IIO_HEADER_WORD =
    {0xbbbbaaaa, 0xddddcccc, 0xffffeeee, 0xabcddcba, 0xfedccdef, 0xdfcbaefd};

} // namespace ocudu
