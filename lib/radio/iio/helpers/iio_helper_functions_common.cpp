// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "iio_helper_functions.h"

using namespace ocudu;

std::string ocudu::iio_get_channel_name(const std::string& channel_type, unsigned channel_id)
{
  return channel_type + std::to_string(channel_id);
}

void ocudu::iio_context_cleanup(::iio_context* context, ocudulog::basic_logger& logger)
{
  if (context == nullptr) {
    return;
  }
  ::iio_context_destroy(context);
  logger.debug("[IIO] IIO context destroyed successfully.");
}

double ocudu::iio_srate_Hz_to_bw_Hz(double srate_Hz)
{
  // TODO: validate that the resulting bandwidth is within the AD936x supported range and snap to a supported value.
  return srate_Hz / 1.536;
}

bool ocudu::iio_check_backend(const std::string& backend)
{
  // TODO: do per-backend syntax validation (e.g. xml: requires a path; serial: requires port and baudrate).
  return backend.find("local:") != std::string::npos || backend.find("xml:") != std::string::npos ||
         backend.find("usb:") != std::string::npos || backend.find("ip:") != std::string::npos ||
         backend.find("serial:") != std::string::npos;
}

std::string ocudu::iio_err_to_str(int err)
{
  char err_char[256];
  ::iio_strerror(-err, err_char, sizeof(err_char));
  return std::string(err_char);
}
