// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_config_iio_validator.h"
#include "helpers/iio_helper_functions.h"
#include "iio_constants.h"
#include "fmt/format.h"
#include <charconv>
#include <cmath>
#include <regex>
#include <string>
#include <string_view>
#include <vector>

using namespace ocudu;

/// Maximum supported sampling rate as defined by the AD936x specification.
static constexpr double iio_max_sampling_rate_Hz = 61.44e6;

/// \brief Validates the format of a free-form key=value arguments string.
///
/// The expected format is "key=value(,key=value)*". Values may contain URI-friendly characters (colons, dots, slashes,
/// digits) needed for entries like "backend=ip:192.168.2.1".
static bool validate_args_format(std::string_view args)
{
  // Empty arguments are valid.
  if (args.empty()) {
    return true;
  }

  std::regex exp_args(
      R"(^([a-zA-Z_][a-zA-Z_0-9]*=[A-Za-z0-9_:./\-]+)(\s*,\s*[a-zA-Z_][a-zA-Z_0-9]*=[A-Za-z0-9_:./\-]+)*$)");
  if (!std::regex_match(args.data(), args.data() + args.size(), exp_args)) {
    fmt::print("iio: arguments '{}' format is invalid.\n", args);
    return false;
  }

  return true;
}

/// Returns true when the given string starts with the given prefix.
static bool starts_with(std::string_view s, std::string_view prefix)
{
  return s.substr(0, prefix.size()) == prefix;
}

/// \brief Validates that tx_port<N>/rx_port<N> arguments have an in-range port index.
///
/// Rejects indices exceeding the maximum number of ports supported by the current implementation.
static bool validate_indexed_ports(std::string_view args)
{
  // Indices of the regular expression groups that capture the port direction and the port index.
  static constexpr unsigned port_direction_group = 1;
  static constexpr unsigned port_index_group     = 2;

  static const std::regex port_regex(R"((tx_port|rx_port)([0-9]+)=)");
  for (auto it = std::cregex_iterator(args.data(), args.data() + args.size(), port_regex), end = std::cregex_iterator();
       it != end;
       ++it) {
    unsigned               index        = 0;
    std::string            digits       = (*it)[port_index_group].str();
    std::from_chars_result parse_result = std::from_chars(digits.data(), digits.data() + digits.size(), index);
    if (parse_result.ec != std::errc() || index >= iio_nof_stream_channels_supported) {
      fmt::print("iio: port index in key '{}{}' is out of range; up to {} channel(s) per stream are supported.\n",
                 (*it)[port_direction_group].str(),
                 digits,
                 iio_nof_stream_channels_supported);
      return false;
    }
  }

  return true;
}

/// \brief Validates the user-supplied IIO backend selector (e.g. "usb:", "ip:192.168.2.1").
///
/// "local:" must be an exact match, while the remaining backends must appear as a prefix of the selector.
static bool is_backend_valid(std::string_view backend)
{
  return backend == "local:" || starts_with(backend, "xml:") || starts_with(backend, "usb:") ||
         starts_with(backend, "ip:") || starts_with(backend, "serial:");
}

/// \brief Validates the number of requested streams.
///
/// The number of transmit and receive streams must be equal, non-zero and not greater than
/// \c iio_nof_streams_supported.
static bool validate_stream_count(const radio_configuration::radio& config)
{
  if (config.tx_streams.size() != config.rx_streams.size()) {
    fmt::print("iio: transmit and receive number of streams must be equal.\n");
    return false;
  }

  if (config.tx_streams.empty() || config.rx_streams.empty()) {
    fmt::print("iio: at least one transmit and one receive stream must be configured.\n");
    return false;
  }

  if (config.tx_streams.size() > iio_nof_streams_supported) {
    fmt::print("iio: only {} TX/RX stream supported.\n", iio_nof_streams_supported);
    return false;
  }

  return true;
}

/// Validates that each stream has at least one channel and at most \c iio_nof_stream_channels_supported channels.
static bool validate_channel_count(const radio_configuration::radio& config)
{
  for (const auto& tx_stream : config.tx_streams) {
    if (tx_stream.channels.empty()) {
      fmt::print("iio: at least one transmit channel must be configured.\n");
      return false;
    }
    if (tx_stream.channels.size() > iio_nof_stream_channels_supported) {
      fmt::print("iio: only {} TX channel(s) per stream is supported.\n", iio_nof_stream_channels_supported);
      return false;
    }
  }

  for (const auto& rx_stream : config.rx_streams) {
    if (rx_stream.channels.empty()) {
      fmt::print("iio: at least one receive channel must be configured.\n");
      return false;
    }
    if (rx_stream.channels.size() > iio_nof_stream_channels_supported) {
      fmt::print("iio: only {} RX channel(s) per stream is supported.\n", iio_nof_stream_channels_supported);
      return false;
    }
  }

  return true;
}

/// Validates that the transmission mode is continuous.
static bool validate_tx_mode(radio_configuration::transmission_mode tx_mode)
{
  if (tx_mode != radio_configuration::transmission_mode::continuous) {
    fmt::print("iio: only continuous TX mode is supported;\n");
    return false;
  }

  return true;
}

/// \brief Validates the device arguments string format, that the optional backend selector is one of the
/// libiio-supported prefixes, that the optional RFIC type is supported and that the optional boolean arguments are
/// valid.
///
/// Example of a valid device args: "backend=ip:192.168.2.1,rfic_type=ad9361,tx_port0=A,rx_port0=A_BALANCED".
static bool validate_device_args(std::string_view args)
{
  if (!validate_args_format(args)) {
    return false;
  }

  if (!validate_indexed_ports(args)) {
    return false;
  }

  // Read the values as the device does.
  std::vector<iio_arg> tokens = split_iio_args(args);

  // Backend is optional; if present, it must use a known libiio prefix.
  if (std::string backend = find_iio_arg(tokens, "backend").value_or(std::string());
      !backend.empty() && !is_backend_valid(backend)) {
    fmt::print("iio: backend '{}' is not supported; expected one of [local:, usb:, ip:, xml:, serial:].\n", backend);
    return false;
  }

  // RFIC type is optional; if present, it must be supported.
  if (std::string rfic_type = find_iio_arg(tokens, "rfic_type").value_or(std::string());
      !rfic_type.empty() && !check_iio_rfic_support(rfic_type)) {
    fmt::print("iio: RFIC type '{}' is not supported.\n", rfic_type);
    return false;
  }

  // Boolean arguments are optional; if present, they must hold a valid boolean.
  for (std::string_view key : {"metrics", "tx_align", "rx_align"}) {
    if (std::optional<std::string> value = find_iio_arg(tokens, key); value && !parse_iio_bool(*value)) {
      fmt::print(
          "iio: invalid value '{}' for argument '{}'; expected one of [1, true, on, 0, false, off].\n", *value, key);
      return false;
    }
  }

  return true;
}

/// Validates the over-the-wire sample format. libiio delivers 16-bit IQ.
static bool validate_otw_format(radio_configuration::over_the_wire_format otw_format)
{
  if ((otw_format != radio_configuration::over_the_wire_format::DEFAULT) &&
      (otw_format != radio_configuration::over_the_wire_format::SC16)) {
    fmt::print("iio: only DEFAULT and SC16 over-the-wire formats are supported.\n");
    return false;
  }

  return true;
}

/// Validates that no power ramping is requested.
static bool validate_power_ramping(float power_ramping_us)
{
  if (power_ramping_us != 0.f) {
    fmt::print("iio: power ramping is not supported.\n");
    return false;
  }

  return true;
}

/// Validates that the sampling rate is a normal floating-point value not greater than the AD936x maximum (61.44 MHz).
static bool validate_sampling_rate(double sampling_rate_Hz)
{
  if (!std::isnormal(sampling_rate_Hz)) {
    fmt::print("iio: malformed sampling rate '{} Hz' provided.\n", sampling_rate_Hz);
    return false;
  }

  if (sampling_rate_Hz > iio_max_sampling_rate_Hz) {
    fmt::print("iio: sampling rate '{} Hz' exceeds the maximum supported one '{} Hz'.\n",
               sampling_rate_Hz,
               iio_max_sampling_rate_Hz);
    return false;
  }

  return true;
}

bool radio_config_iio_config_validator::is_configuration_valid(const radio_configuration::radio& config) const
{
  if (!validate_stream_count(config)) {
    return false;
  }

  if (!validate_channel_count(config)) {
    return false;
  }

  if (!validate_tx_mode(config.tx_mode)) {
    return false;
  }

  if (!validate_device_args(config.args)) {
    return false;
  }

  if (!validate_otw_format(config.otw_format)) {
    return false;
  }

  if (!validate_power_ramping(config.power_ramping_us)) {
    return false;
  }

  if (!validate_sampling_rate(config.sampling_rate_Hz)) {
    return false;
  }

  return true;
}
