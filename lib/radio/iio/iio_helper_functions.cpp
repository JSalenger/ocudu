/*
 *
 * Copyright 2021-2025 Software Radio Systems Limited
 *
 * By using this file, you agree to the terms and conditions set
 * forth in the LICENSE file which can be found at the top level of
 * the distribution.
 *
 */

#include "iio_helper_functions.h"

using namespace ocudu;

std::string ocudu::iio_get_channel_name(const std::string channel_type, unsigned channel_id)
{
  std::string iio_channel_name = channel_type + std::to_string(channel_id);
  return iio_channel_name;
}

bool ocudu::iio_attr_write_error_check(unsigned                channel_id,
                                       ::iio_channel*          channel,
                                       const std::string       attribute,
                                       std::string             attr_val,
                                       ocudulog::basic_logger& logger)
{
#ifdef IIO_LEGACY
  int err_value = (int)::iio_channel_attr_write(channel, attribute.c_str(), attr_val.c_str());
#else
  const ::iio_attr* attribute_iio = ::iio_channel_find_attr(channel, attribute.c_str());
  if (attribute_iio == nullptr) {
    logger.error("[IIO] Undefined attribute '{}' for channel {}.", attribute, channel_id);
    return false;
  }
  int err_value = (int)::iio_attr_write_string(attribute_iio, attr_val.c_str());
#endif
  if (err_value < 0) {
    logger.error("[IIO] Error '{}' when writing to channel {}. Unsuppoprted "
                 "attribute '{}' with value '{}'.",
                 iio_err_to_str(err_value),
                 channel_id,
                 attribute,
                 attr_val);
    return false;
  }
  return true;
}

bool ocudu::iio_longlong_attr_write_error_check(unsigned                channel_id,
                                                ::iio_channel*          channel,
                                                const std::string       attribute,
                                                long long               attr_val,
                                                ocudulog::basic_logger& logger)
{
#ifdef IIO_LEGACY
  int err_value = (int)::iio_channel_attr_write_longlong(channel, attribute.c_str(), attr_val);
#else
  const ::iio_attr* attribute_iio = ::iio_channel_find_attr(channel, attribute.c_str());
  if (attribute_iio == nullptr) {
    logger.error("[IIO] Undefined attribute '{}' for channel {}.", attribute, channel_id);
    return false;
  }
  int err_value = (int)::iio_attr_write_longlong(attribute_iio, attr_val);
#endif
  if (err_value < 0) {
    logger.error("[IIO] Error '{}' when writing to channel {}. Unsuppoprted "
                 "attribute '{} with value '{}'.",
                 iio_err_to_str(err_value),
                 channel_id,
                 attribute,
                 attr_val);
    return false;
  }
  return true;
}

void ocudu::iio_tx_stream_cleanup(
#ifdef IIO_LEGACY
    ::iio_buffer*               tx_stream,
    std::vector<::iio_channel*> tx_i,
#else
    ::iio_stream*        tx_stream,
    ::iio_buffer*        tx_buffer,
    ::iio_channels_mask* tx_mask,
#endif
    std::string             iio_stream_type,
    ocudulog::basic_logger& logger)
{
#ifdef IIO_LEGACY
  // Destroy Tx streamer (buffer).
  if (tx_stream) {
    ::iio_buffer_destroy(tx_stream);
    logger.debug("[IIO] Tx streamer (buffer) destroyed succesfully for IIO "
                 "device type {}.",
                 iio_stream_type);
  }

  // Disable the Tx streaming channels.
  for (unsigned ix = 0, ix_last = tx_i.size(); ix != ix_last; ++ix) {
    if (tx_i[ix]) {
      ::iio_channel_disable(tx_i[ix]);
    }
  }
#else
  // Destroy Tx streams.
  if (tx_stream) {
    ::iio_stream_destroy(tx_stream);
    logger.debug("[IIO] Tx stream destroyed succesfully for IIO device type {}.", iio_stream_type);
  }

  // Destroy Tx buffers.
  if (tx_buffer) {
    ::iio_buffer_destroy(tx_buffer);
    logger.debug("[IIO] Tx buffer destroyed succesfully for IIO device type {}.", iio_stream_type);
  }

  // Destroy Tx channel mask.
  if (tx_mask) {
    ::iio_channels_mask_destroy(tx_mask);
    logger.debug("[IIO] Tx channel mask destroyed succesfully for IIO device type {}.", iio_stream_type);
  }
#endif
}

void ocudu::iio_rx_stream_cleanup(
#ifdef IIO_LEGACY
    ::iio_buffer*               rx_stream,
    std::vector<::iio_channel*> rx_i,
#else
    ::iio_stream*        rx_stream,
    ::iio_buffer*        rx_buffer,
    ::iio_channels_mask* rx_mask,
#endif
    std::string             iio_stream_type,
    ocudulog::basic_logger& logger)
{
#ifdef IIO_LEGACY
  // Destroy Rx streamer (buffer).
  if (rx_stream) {
    ::iio_buffer_destroy(rx_stream);
    logger.debug("[IIO] Rx streamer (buffer) destroyed succesfully for IIO "
                 "device type {}.",
                 iio_stream_type);
  }

  // Disable the Tx streaming channels.
  for (unsigned ix = 0, ix_last = rx_i.size(); ix != ix_last; ++ix) {
    if (rx_i[ix]) {
      ::iio_channel_disable(rx_i[ix]);
    }
  }
#else
  // Destroy Rx streams.
  if (rx_stream) {
    ::iio_stream_destroy(rx_stream);
    logger.debug("[IIO] Rx stream destroyed succesfully for IIO device type {}.", iio_stream_type);
  }

  // Destroy Rx buffers.
  if (rx_buffer) {
    ::iio_buffer_destroy(rx_buffer);
    logger.debug("[IIO] Rx buffer destroyed succesfully for IIO device type {}.", iio_stream_type);
  }

  // Destroy Rx channel mask.
  if (rx_mask) {
    ::iio_channels_mask_destroy(rx_mask);
    logger.debug("[IIO] Rx channel mask destroyed succesfully for IIO device type {}.", iio_stream_type);
  }
#endif
}

void ocudu::iio_context_cleanup(::iio_context* context, ocudulog::basic_logger& logger)
{
  // Destroy IIO context.
  if (context) {
    ::iio_context_destroy(context);
    logger.debug("[IIO] IIO context destroyed succesfully.");
  }
}

double ocudu::iio_srate_Hz_to_bw_Hz(double srate_Hz)
{
  // *** TBD: PROPERLY IMPLEMENT (e.g., check supported configuration values).
  return srate_Hz / 1.536;
}

bool ocudu::iio_check_backend(std::string backend)
{
  // TBD: BETTER VALIDATION (e.g., 'xml:' forcefully requires a path, 'serial:'
  // forcefully requies port, baudrate, etc.)
  if (backend.find("local:") == std::string::npos && backend.find("xml:") == std::string::npos &&
      backend.find("usb:") == std::string::npos && backend.find("ip:") == std::string::npos &&
      backend.find("serial:") == std::string::npos) {
    return false;
  }
  return true;
}

std::string ocudu::iio_err_to_str(int err)
{
  char err_char[256];
  ::iio_strerror(-err, err_char, sizeof(err_char));
  return std::string(err_char);
}
