// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include <cstdint>
#include <optional>

namespace ocudu {

/// Reader of the live FPGA timestamping sample counter.
class iio_fpga_time_reader
{
public:
  virtual ~iio_fpga_time_reader() = default;

  /// \brief Reads the live value of the FPGA timestamping sample counter.
  /// \return The current FPGA time in samples, or \c std::nullopt if it is not accessible.
  [[nodiscard]] virtual std::optional<uint64_t> get_fpga_time() const = 0;
};

} // namespace ocudu
