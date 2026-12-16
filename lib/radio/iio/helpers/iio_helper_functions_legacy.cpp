// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "iio_helper_functions.h"
#include <cerrno>
#include <cstring>

using namespace ocudu;

::iio_context* ocudu::iio_context_create(const std::string& backend, ocudulog::basic_logger& logger)
{
  if (backend.empty()) {
    logger.debug("[IIO] Creating libiio context using auto-discovery.");
  } else {
    logger.debug("[IIO] Creating libiio context from URI '{}'.", backend);
  }
  ::iio_context* context =
      backend.empty() ? ::iio_create_default_context() : ::iio_create_context_from_uri(backend.c_str());

  if (context == nullptr) {
    // v0.x reports the failure cause via errno.
    logger.error("[IIO] Failed to create libiio context (backend '{}'): {}.",
                 backend.empty() ? std::string("auto") : backend,
                 std::strerror(errno));
  }

  return context;
}

bool ocudu::iio_attr_write_string_checked(unsigned                channel_id,
                                          const ::iio_channel*    channel,
                                          const std::string&      attribute,
                                          const std::string&      attr_val,
                                          ocudulog::basic_logger& logger)
{
  if (int err_value = static_cast<int>(::iio_channel_attr_write(channel, attribute.c_str(), attr_val.c_str()));
      err_value < 0) {
    logger.error("[IIO] Error '{}' when writing string attribute '{}'='{}' on channel {}.",
                 iio_err_to_str(err_value),
                 attribute,
                 attr_val,
                 channel_id);
    return false;
  }

  return true;
}

bool ocudu::iio_attr_write_longlong_checked(unsigned                channel_id,
                                            const ::iio_channel*    channel,
                                            const std::string&      attribute,
                                            long long               attr_val,
                                            ocudulog::basic_logger& logger)
{
  if (int err_value = static_cast<int>(::iio_channel_attr_write_longlong(channel, attribute.c_str(), attr_val));
      err_value < 0) {
    logger.error("[IIO] Error '{}' when writing longlong attribute '{}'={} on channel {}.",
                 iio_err_to_str(err_value),
                 attribute,
                 attr_val,
                 channel_id);
    return false;
  }

  return true;
}
