// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "iio_mmap_register_block.h"
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>

using namespace ocudu;

iio_mmap_register_block::iio_mmap_register_block(uint64_t                phys_address,
                                                 size_t                  size_bytes,
                                                 ocudulog::basic_logger& logger)
{
  fd = ::open("/dev/mem", O_RDWR | O_SYNC);
  if (fd == -1) {
    logger.warning(
        "[IIO] Could not open '/dev/mem' to map register block at {:#x}. Error: '{}'", phys_address, ::strerror(errno));
    return;
  }

  void* mapping = ::mmap(nullptr, size_bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, static_cast<off_t>(phys_address));
  if (mapping == MAP_FAILED) {
    logger.warning("[IIO] Could not map register block at {:#x} of size {} bytes: {}",
                   phys_address,
                   size_bytes,
                   ::strerror(errno));
    ::close(fd);
    fd = -1;
    return;
  }

  regs        = static_cast<volatile uint32_t*>(mapping);
  mapped_size = size_bytes;
}

iio_mmap_register_block::~iio_mmap_register_block()
{
  if (regs != nullptr) {
    // munmap() takes a non-volatile pointer, so the volatile qualifier of the register view is cast away.
    ::munmap(const_cast<uint32_t*>(regs), mapped_size);
  }
  if (fd != -1) {
    ::close(fd);
  }
}
