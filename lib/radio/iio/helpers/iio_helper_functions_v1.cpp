// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "iio_helper_functions.h"

using namespace ocudu;

::iio_context* ocudu::iio_context_create(const iio_args_t& parsed, ocudulog::basic_logger& logger)
{
  const char* uri = parsed.backend.empty() ? nullptr : parsed.backend.c_str();

  if (uri == nullptr) {
    logger.debug("[IIO] Creating libiio context using auto-discovery.");
  } else {
    logger.debug("[IIO] Creating libiio context from URI '{}'.", parsed.backend);
  }
  ::iio_context* context = ::iio_create_context(nullptr, uri);

  if (auto err = ::iio_err(context); err != 0) {
    logger.error("[IIO] Failed to create libiio context (backend '{}'): {}.",
                 parsed.backend.empty() ? std::string("auto") : parsed.backend,
                 iio_err_to_str(err));
    return nullptr;
  }

  return context;
}

bool ocudu::iio_attr_write_string_checked(unsigned                channel_id,
                                          ::iio_channel*          channel,
                                          const std::string&      attribute,
                                          const std::string&      attr_val,
                                          ocudulog::basic_logger& logger)
{
  const ::iio_attr* attribute_iio = ::iio_channel_find_attr(channel, attribute.c_str());
  if (attribute_iio == nullptr) {
    logger.error("[IIO] Undefined attribute '{}' for channel {}.", attribute, channel_id);
    return false;
  }

  int err_value = static_cast<int>(::iio_attr_write_string(attribute_iio, attr_val.c_str()));
  if (err_value < 0) {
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
                                            ::iio_channel*          channel,
                                            const std::string&      attribute,
                                            long long               attr_val,
                                            ocudulog::basic_logger& logger)
{
  const ::iio_attr* attribute_iio = ::iio_channel_find_attr(channel, attribute.c_str());
  if (attribute_iio == nullptr) {
    logger.error("[IIO] Undefined attribute '{}' for channel {}.", attribute, channel_id);
    return false;
  }

  int err_value = static_cast<int>(::iio_attr_write_longlong(attribute_iio, attr_val));
  if (err_value < 0) {
    logger.error("[IIO] Error '{}' when writing longlong attribute '{}'={} on channel {}.",
                 iio_err_to_str(err_value),
                 attribute,
                 attr_val,
                 channel_id);
    return false;
  }

  return true;
}
