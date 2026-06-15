// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/ocudulog/ocudulog.h"
#include <iio.h>
#include <string>

namespace ocudu {

/// Returns a channel name as required by IIO functions (e.g. "voltage0").
std::string iio_get_channel_name(const std::string& channel_type, unsigned channel_id);

/// \brief Writes a string-valued attribute on a libiio channel.
///
/// The implementation is provided by the libiio version-specific source file.
///
/// \return true on success, false otherwise.
bool iio_attr_write_string_checked(unsigned                channel_id,
                                   ::iio_channel*          channel,
                                   const std::string&      attribute,
                                   const std::string&      attr_val,
                                   ocudulog::basic_logger& logger);

/// \brief Writes a long-long-valued attribute on a libiio channel.
///
/// \return true on success, false otherwise.
bool iio_attr_write_longlong_checked(unsigned                channel_id,
                                     ::iio_channel*          channel,
                                     const std::string&      attribute,
                                     long long               attr_val,
                                     ocudulog::basic_logger& logger);

/// Frees an IIO context.
void iio_context_cleanup(::iio_context* context, ocudulog::basic_logger& logger);

/// Returns a default analog bandwidth in Hz for a given sampling rate in Hz.
double iio_srate_Hz_to_bw_Hz(double srate_Hz);

/// Validates the user-supplied IIO backend selector (e.g. "usb:", "ip:192.168.2.1").
bool iio_check_backend(const std::string& backend);

/// Converts a libiio integer error value into a string.
std::string iio_err_to_str(int err);

} // namespace ocudu
