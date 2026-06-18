// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "iio_helper_functions.h"
#include <charconv>
#include <optional>
#include <regex>

using namespace ocudu;

namespace {
/// RFIC descriptor storing IIO-defined names.
struct rfic_descriptor {
  /// IIO-defined names of the supported RFIC, e.g. ad9361.
  const char* rfic;
  /// IIO-defined name of the TX streaming device corresponding to the supported RFIC.
  const char* tx_streamer;
  /// IIO-defined name of the RX streaming device corresponding to the supported RFIC
  const char* rx_streamer;
};
} // namespace

/// Currently only AD936x RFIC devices are supported.
static constexpr unsigned NOF_SUPPORTED_RFIC = 1;

/// IIO-defined names of the supported RFIC types.
static constexpr std::array<rfic_descriptor, NOF_SUPPORTED_RFIC> supported_rfics = {
    rfic_descriptor{.rfic = "ad9361", .tx_streamer = "cf-ad9361-dds-core-lpc", .rx_streamer = "cf-ad9361-lpc"}};

bool ocudu::check_iio_rfic_support(const std::string& rfic_type)
{
  for (unsigned i = 0, e = supported_rfics.size(); i != e; ++i) {
    if (rfic_type == supported_rfics[i].rfic) {
      return true;
    }
  }

  return false;
}

void ocudu::list_supported_iio_rfic()
{
  // Print supported RFIC types.
  fmt::memory_buffer buf;
  fmt::format_to(std::back_inserter(buf), "Supported IIO device types: ");
  for (auto it = supported_rfics.begin(); it != supported_rfics.end(); ++it) {
    if (it != supported_rfics.begin()) {
      fmt::format_to(std::back_inserter(buf), ", ");
    }
    fmt::format_to(std::back_inserter(buf), "{}", it->rfic);
  }
  fmt::println("{}.", fmt::to_string(buf));
}

const char* ocudu::get_iio_tx_streamer_name(const std::string& rfic_type)
{
  for (unsigned i = 0, e = supported_rfics.size(); i != e; ++i) {
    if (rfic_type == supported_rfics[i].rfic) {
      return supported_rfics[i].tx_streamer;
    }
  }

  return "";
}

const char* ocudu::get_iio_rx_streamer_name(const std::string& rfic_type)
{
  for (unsigned i = 0, e = supported_rfics.size(); i != e; ++i) {
    if (rfic_type == supported_rfics[i].rfic) {
      return supported_rfics[i].rx_streamer;
    }
  }

  return "";
}

::iio_device* ocudu::iio_device_find(::iio_context* context, const std::string& device)
{
  return ::iio_context_find_device(context, device.data());
}

expected<::iio_channel*, std::string> ocudu::find_channel(::iio_device* device, const char* chn_id, bool is_tx)
{
  ::iio_channel* channel = ::iio_device_find_channel(device, chn_id, is_tx);
  if (channel == nullptr) {
    return make_unexpected(
        fmt::format("[IIO] Couldn't find the PHY device {} channel '{}'", is_tx ? "TX" : "RX", chn_id));
  }

  return channel;
}

expected<::iio_channel*, std::string> ocudu::find_voltage_channel(::iio_device* device, unsigned index, bool is_tx)
{
  return find_channel(device, fmt::format("voltage{}", index).c_str(), is_tx);
}

expected<::iio_channel*, std::string> ocudu::find_altvoltage_channel(::iio_device* device, unsigned index)
{
  // Both \c altvoltage LO channels are exposed as outputs (DDS) regardless of the RF direction they tune.
  return find_channel(device, fmt::format("altvoltage{}", index).c_str(), true);
}

std::string ocudu::get_iio_channel_name(const std::string& channel_type, unsigned channel_id)
{
  return fmt::format("{}{}", channel_type, channel_id);
}

/// Parses an indexed port key like tx_port<N>/rx_port<N>, returning the port index on match.
static std::optional<unsigned> match_indexed_port(const std::string& key, const std::string& prefix)
{
  if (key.compare(0, prefix.size(), prefix) != 0) {
    return std::nullopt;
  }

  const std::string suffix = key.substr(prefix.size());
  if (suffix.empty()) {
    return std::nullopt;
  }

  unsigned    port_index = 0;
  const char* last       = suffix.data() + suffix.size();
  auto [ptr, ec]         = std::from_chars(suffix.data(), last, port_index);
  if (ec != std::errc() || ptr != last) {
    return std::nullopt;
  }

  return port_index;
}

iio_args_t ocudu::parse_iio_args(const std::string& args, ocudulog::basic_logger& logger)
{
  iio_args_t parsed;

  // Nothing to parse, return.
  if (args.empty()) {
    return parsed;
  }

  // The validator already enforces the key=value(,key=value)* format, so we can iterate args token-by-token.
  static const std::regex token_regex(R"(([a-zA-Z_][a-zA-Z_0-9]*)=([A-Za-z0-9_:./\-]+))");
  auto                    begin = std::sregex_iterator(args.begin(), args.end(), token_regex);
  auto                    end   = std::sregex_iterator();
  for (auto it = begin; it != end; ++it) {
    const std::string key   = (*it)[1].str();
    const std::string value = (*it)[2].str();

    if (key == "backend") {
      parsed.backend = value;
      continue;
    }
    if (key == "rfic_type") {
      parsed.rfic_type = value;
      continue;
    }
    if (auto chain = match_indexed_port(key, "tx_port")) {
      parsed.tx_ports[*chain] = value;
      continue;
    }
    if (auto chain = match_indexed_port(key, "rx_port")) {
      parsed.rx_ports[*chain] = value;
      continue;
    }

    logger.warning("[IIO] Ignoring unknown argument key '{}' in device args.", key);
  }

  return parsed;
}

void ocudu::iio_context_cleanup(::iio_context* context, ocudulog::basic_logger& logger)
{
  if (context == nullptr) {
    return;
  }
  ::iio_context_destroy(context);
  logger.debug("[IIO] IIO context destroyed successfully.");
}

double ocudu::get_iio_bw_Hz(double srate_Hz)
{
  // TODO: validate that the resulting bandwidth is within the AD936x supported range and snap to a supported value.
  return srate_Hz / 1.536;
}

std::string ocudu::iio_err_to_str(int err)
{
  char err_char[256];
  ::iio_strerror(-err, err_char, sizeof(err_char));
  return std::string(err_char);
}
