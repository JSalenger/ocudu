// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/ocudulog/ocudulog.h"
#include "ocudu/support/ocudu_assert.h"
#include <cstddef>
#include <cstdint>
#include <utility>

namespace ocudu {

/// \brief RAII wrapper mapping a physical register block into user space through /dev/mem device.
///
/// Provides access to custom FPGA control registers that are not reachable via the libiio device register interface. It
/// is only meaningful when the gNB runs on the SoC implementing the timestamping design, i.e. the libiio 'local'
/// backend.
class iio_mmap_register_block
{
public:
  /// \brief Maps \c size_bytes starting at physical address \c phys_address.
  /// \note Use is_valid() to check whether the mapping succeeded before accessing any register.
  iio_mmap_register_block(uint64_t phys_address, size_t size_bytes, ocudulog::basic_logger& logger);

  ~iio_mmap_register_block();

  iio_mmap_register_block(const iio_mmap_register_block&)            = delete;
  iio_mmap_register_block& operator=(const iio_mmap_register_block&) = delete;
  iio_mmap_register_block& operator=(iio_mmap_register_block&&)      = delete;

  iio_mmap_register_block(iio_mmap_register_block&& other) noexcept :
    fd(std::exchange(other.fd, -1)),
    regs(std::exchange(other.regs, nullptr)),
    mapped_size(std::exchange(other.mapped_size, 0))
  {
  }

  /// Returns true if the register block was mapped successfully.
  [[nodiscard]] bool is_valid() const { return regs != nullptr; }

  /// Reads the 32-bit register at the given byte offset within the mapped block.
  [[nodiscard]] uint32_t read_u32(unsigned byte_offset) const
  {
    ocudu_assert(is_valid(), "Reading from an unmapped register block");
    ocudu_assert(byte_offset % sizeof(uint32_t) == 0, "Register offset {} is not word-aligned", byte_offset);
    ocudu_assert(byte_offset + sizeof(uint32_t) <= mapped_size, "Register offset {} is out of range", byte_offset);

    return regs[byte_offset / sizeof(uint32_t)];
  }

private:
  /// File descriptor.
  int fd = -1;
  /// Pointer to the mapped register block, or nullptr when the mapping failed.
  volatile uint32_t* regs = nullptr;
  /// Size in bytes of the mapped region.
  size_t mapped_size = 0;
};

} // namespace ocudu
