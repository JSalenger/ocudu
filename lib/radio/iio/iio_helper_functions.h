/*
 *
 * Copyright 2021-2025 Software Radio Systems Limited
 *
 * By using this file, you agree to the terms and conditions set
 * forth in the LICENSE file which can be found at the top level of
 * the distribution.
 *
 */

#pragma once

#include "ocudu/ocudulog/ocudulog.h"
#ifdef IIO_LEGACY
#include <iio.h>
#else
#include <iio/iio.h>
#endif
#include <string>

namespace ocudu {

/// \brief Returns a channel name as required by IIO functions.
std::string iio_get_channel_name(const std::string channel_type, unsigned channel_id);

/// \brief Write a long long IIO channel attribute.
/// \return true on success, false otherwise.
bool iio_attr_write_error_check(unsigned                channel_id,
                                ::iio_channel*          channel,
                                const std::string       attribute,
                                std::string             attr_val,
                                ocudulog::basic_logger& logger);

/// \brief Write a character-based IIO channel attribute.
/// \return true on success, false otherwise.
bool iio_longlong_attr_write_error_check(unsigned                channel_id,
                                         ::iio_channel*          channel,
                                         const std::string       attribute,
                                         long long               attr_val,
                                         ocudulog::basic_logger& logger);

/// \brief Check the return value of IIO 'attr_write' function.
bool iio_attr_write_error_check(unsigned                channel_id,
                                int                     err_value,
                                const std::string       attribute,
                                ocudulog::basic_logger& logger);

/// \brief Write long long channel attribute.
bool iio_write_channel_attribute_longlong(::iio_channel*          channel,
                                          unsigned                channel_id,
                                          const std::string       attribute,
                                          long long               value,
                                          ocudulog::basic_logger& logger);

/// \brief Free Tx stream resources.
void iio_tx_stream_cleanup(
#ifdef IIO_LEGACY
    ::iio_buffer*               tx_stream,
    std::vector<::iio_channel*> tx_i,
#else
    ::iio_stream*        tx_stream,
    ::iio_buffer*        tx_buffer,
    ::iio_channels_mask* tx_mask,
#endif
    std::string             iio_stream_type,
    ocudulog::basic_logger& logger);

/// \brief Free Rx stream resources.
void iio_rx_stream_cleanup(
#ifdef IIO_LEGACY
    ::iio_buffer*               tx_stream,
    std::vector<::iio_channel*> rx_i,
#else
    ::iio_stream*        rx_stream,
    ::iio_buffer*        rx_buffer,
    ::iio_channels_mask* rx_mask,
#endif
    std::string             iio_stream_type,
    ocudulog::basic_logger& logger);

/// \brief Free IIO context resources.
void iio_context_cleanup(::iio_context* context, ocudulog::basic_logger& logger);

/// \brief Returns the analog bandwidth associated to a given sampling rate for
/// an IIO device.
double iio_srate_Hz_to_bw_Hz(double srate_Hz);

/// \brief Validates the backend type specified by the user.
bool iio_check_backend(std::string backend);

/// \brief Converts an integer error value into a string.
std::string iio_err_to_str(int err);

} // namespace ocudu
