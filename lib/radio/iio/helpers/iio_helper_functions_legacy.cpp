// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "iio_helper_functions.h"

using namespace ocudu;

bool ocudu::iio_attr_write_string_checked(unsigned                channel_id,
                                          ::iio_channel*          channel,
                                          const std::string&      attribute,
                                          const std::string&      attr_val,
                                          ocudulog::basic_logger& logger)
{
  int err_value = static_cast<int>(::iio_channel_attr_write(channel, attribute.c_str(), attr_val.c_str()));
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
  int err_value = static_cast<int>(::iio_channel_attr_write_longlong(channel, attribute.c_str(), attr_val));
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
