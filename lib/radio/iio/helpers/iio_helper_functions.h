// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/adt/complex.h"
#include "ocudu/adt/expected.h"
#include "ocudu/adt/span.h"
#include "ocudu/gateways/baseband/baseband_gateway_timestamp.h"
#include "ocudu/ocudulog/ocudulog.h"
#include <cstdint>
#include <cstring>
#include <iio.h>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ocudu {

/// \brief Parsed radio device arguments string.
///
/// Populated by \ref parse_iio_args. Fields hold the raw string values supplied by the user; an empty string means the
/// key was not provided.
struct iio_args_t {
  /// libiio backend selector (e.g. "usb:", "ip:192.168.2.1").
  std::string backend;
  /// AD936x RFIC type label (e.g. "ad9361").
  std::string rfic_type;
  /// AD936x TX RF port associated with a particular channel index, parsed from "tx_port<N>" arguments.
  std::unordered_map<unsigned, std::string> tx_ports;
  /// AD936x RX RF port associated with a particular channel index, parsed from "rx_port<N>" arguments.
  std::unordered_map<unsigned, std::string> rx_ports;
  /// Enables periodic streaming metrics reports, parsed from the "metrics" argument (e.g. "metrics=1").
  bool enable_metrics = false;
  /// Aligns the transmit DMA blocks with the transmit buffers and pushes them as soon as they are full, parsed from the
  /// "tx_align" argument.
  bool enable_tx_block_alignment = true;
  /// Aligns the receive DMA blocks with the lower PHY slot grid, parsed from the "rx_align" argument.
  bool enable_rx_block_alignment = true;
};

/// Returns true if the requested RFIC is supported, false otherwise.
[[nodiscard]] bool check_iio_rfic_support(std::string_view rfic_type);

/// Lists the supported RFIC.
void list_supported_iio_rfic();

/// \brief Returns a TX streamer name as required by IIO functions (e.g. "cf-ad9361-dds-core-lpc").
/// \return The streamer name, or \c std::nullopt if the RFIC type is not supported.
[[nodiscard]] std::optional<const char*> get_iio_tx_streamer_name(std::string_view rfic_type);

/// \brief Returns an RX streamer name as required by IIO functions (e.g. "cf-ad9361-lpc").
/// \return The streamer name, or \c std::nullopt if the RFIC type is not supported.
[[nodiscard]] std::optional<const char*> get_iio_rx_streamer_name(std::string_view rfic_type);

/// Returns a channel name as required by IIO functions (e.g. "voltage0").
[[nodiscard]] std::string get_iio_channel_name(std::string_view channel_type, unsigned channel_id);

/// Device argument given as a key-value pair.
struct iio_arg {
  /// Argument key.
  std::string key;
  /// Argument value.
  std::string value;
};

/// \brief Splits the device arguments string into key-value pairs, in order of appearance.
///
/// Whitespace around the separating commas is not part of the keys or values.
[[nodiscard]] std::vector<iio_arg> split_iio_args(std::string_view args);

/// Returns the value of the last argument with the given key, or \c std::nullopt if the key is not present.
[[nodiscard]] std::optional<std::string> find_iio_arg(span<const iio_arg> tokens, std::string_view key);

/// \brief Parses a boolean argument value.
///
/// Accepts "1", "true" and "on" as \c true, and "0", "false" and "off" as \c false.
/// \return The parsed value, or \c std::nullopt if the value is not a valid boolean.
[[nodiscard]] std::optional<bool> parse_iio_bool(std::string_view value);

/// \brief Parses the arguments string into known keys.
///
/// The expected format is \c key=value(,key=value)* and is validated by the configuration validator before being passed
/// here.
[[nodiscard]] iio_args_t parse_iio_args(std::string_view args, ocudulog::basic_logger& logger);

/// \brief Opens an IIO context for the given libiio backend.
///
/// The function name is shared between the v0.x and v1.x implementations.
///
/// \param[in] backend libiio backend selector (e.g. "ip:192.168.2.1"). An empty string selects auto-discovery.
/// \param[in] logger  Logger.
/// \return The open context on success, \c nullptr otherwise.
[[nodiscard]] ::iio_context* iio_context_create(const std::string& backend, ocudulog::basic_logger& logger);

/// Returns a pointer to an IIO device from an already created context.
[[nodiscard]] ::iio_device* iio_device_find(const ::iio_context* context, const std::string& device);

/// \brief Finds a channel with the given name in the passed device.
///
/// \param[in] device IIO device that owns the channel.
/// \param[in] chn_id Channel name as expected by libiio (e.g. "voltage0").
/// \param[in] is_tx  Set to true to look up an output channel, false for an input channel.
/// \return A pointer to the channel on success, an error description otherwise.
[[nodiscard]] expected<::iio_channel*, std::string>
find_channel(const ::iio_device* device, const std::string& chn_id, bool is_tx);

/// Finds a 'voltage' channel with the given index and direction in the provided device.
[[nodiscard]] expected<::iio_channel*, std::string>
find_voltage_channel(const ::iio_device* device, unsigned index, bool is_tx);

/// \brief Finds an 'altvoltage' channel with the given index in the provided device.
///
/// \note In the PHY both \c altvoltage LO channels are exposed as outputs (DDS) regardless of the RF direction tuned.
/// \note If a streaming device needs to access \c altvoltage channels, it must set \c is_tx argument.
[[nodiscard]] expected<::iio_channel*, std::string>
find_altvoltage_channel(const ::iio_device* device, unsigned index, bool is_tx = true);

/// \brief Writes a string-valued attribute on a libiio channel.
///
/// The implementation is provided by the libiio version-specific source file.
///
/// \return true on success, false otherwise.
[[nodiscard]] bool iio_attr_write_string_checked(unsigned                channel_id,
                                                 const ::iio_channel*    channel,
                                                 const std::string&      attribute,
                                                 const std::string&      attr_val,
                                                 ocudulog::basic_logger& logger);

/// \brief Writes a long-long-valued attribute on a libiio channel.
/// \return true on success, false otherwise.
[[nodiscard]] bool iio_attr_write_longlong_checked(unsigned                channel_id,
                                                   const ::iio_channel*    channel,
                                                   const std::string&      attribute,
                                                   long long               attr_val,
                                                   ocudulog::basic_logger& logger);

/// Frees an IIO context.
void iio_context_cleanup(::iio_context* context, ocudulog::basic_logger& logger);

/// Returns a default analog bandwidth in Hz for a given sampling rate in Hz.
[[nodiscard]] double get_iio_bw_Hz(double srate_Hz);

/// Converts a libiio integer error value into a string.
[[nodiscard]] std::string iio_err_to_str(int err);

/// \brief Writes the packet header at the start of the given buffer (backed by a DMA block).
///
/// The header occupies the first \ref iio_header_length \c ci16_t samples of the buffer:
/// the six \ref iio_header_words sync words followed by the 64-bit timestamp.
///
/// \param[out] buffer Output buffer where the header must be inserted.
/// \param[in]  ts     Timestamp written into the header.
void write_iio_packet_header(span<ci16_t> buffer, baseband_gateway_timestamp ts);

/// \brief Returns a 32-bit word of the in-band packet header, as laid out in memory by the FPGA.
///
/// \param[in] header Samples starting at the beginning of the header.
/// \param[in] i_word Index of the word, i.e., of the sample that carries it.
[[nodiscard]] inline uint32_t get_iio_header_word(span<const ci16_t> header, unsigned i_word)
{
  uint32_t word;
  std::memcpy(&word, &header[i_word], sizeof(word));
  return word;
}

/// \brief Parses and validates the in-band packet header at the start of a DMA block.
///
/// \param[in] block Block whose first \ref iio_header_length words hold the header.
/// \return The header timestamp on success, an error when any sync word does not match \ref iio_header_words.
[[nodiscard]] expected<baseband_gateway_timestamp> parse_iio_packet_header(span<const ci16_t> block);

} // namespace ocudu
