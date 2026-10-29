// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "../iio_constants.h"
#include "iio_helper_functions.h"
#include "ocudu/support/ocudu_assert.h"
#include <charconv>
#include <cstring>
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
  return std::any_of(supported_rfics.begin(), supported_rfics.end(), [&rfic_type](const auto& supported_rfic) {
    return rfic_type == supported_rfic.rfic;
  });
}

void ocudu::list_supported_iio_rfic()
{
  // Print supported RFIC types.
  fmt::println("Supported IIO device types: {}", fmt::join(supported_rfics, ", "));
}

const char* ocudu::get_iio_tx_streamer_name(const std::string& rfic_type)
{
  for (const auto& supported_rfic : supported_rfics) {
    if (rfic_type == supported_rfic.rfic) {
      return supported_rfic.tx_streamer;
    }
  }

  return "";
}

const char* ocudu::get_iio_rx_streamer_name(const std::string& rfic_type)
{
  for (const auto& supported_rfic : supported_rfics) {
    if (rfic_type == supported_rfic.rfic) {
      return supported_rfic.rx_streamer;
    }
  }

  return "";
}

::iio_device* ocudu::iio_device_find(::iio_context* context, const std::string& device)
{
  return ::iio_context_find_device(context, device.data());
}

std::string ocudu::get_iio_channel_name(const std::string& channel_type, unsigned channel_id)
{
  return fmt::format("{}{}", channel_type, channel_id);
}

expected<::iio_channel*, std::string> ocudu::find_channel(::iio_device* device, const std::string& chn_id, bool is_tx)
{
  ::iio_channel* channel = ::iio_device_find_channel(device, chn_id.c_str(), is_tx);
  if (channel == nullptr) {
    return make_unexpected(
        fmt::format("[IIO] Couldn't find the PHY device {} channel '{}'", is_tx ? "TX" : "RX", chn_id));
  }

  return channel;
}

expected<::iio_channel*, std::string> ocudu::find_voltage_channel(::iio_device* device, unsigned index, bool is_tx)
{
  return find_channel(device, get_iio_channel_name("voltage", index), is_tx);
}

expected<::iio_channel*, std::string> ocudu::find_altvoltage_channel(::iio_device* device, unsigned index, bool is_tx)
{
  return find_channel(device, get_iio_channel_name("altvoltage", index), is_tx);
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

/// Parses a boolean argument value. Invalid values are ignored, leaving \c result unchanged.
static void
parse_bool_arg(const std::string& key, const std::string& value, bool& result, ocudulog::basic_logger& logger)
{
  if (value == "1" || value == "true" || value == "on") {
    result = true;
  } else if (value == "0" || value == "false" || value == "off") {
    result = false;
  } else {
    logger.warning("[IIO] Ignoring invalid value '{}' for argument '{}'.", value, key);
  }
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
    if (key == "metrics") {
      parse_bool_arg(key, value, parsed.enable_metrics, logger);
      continue;
    }
    if (key == "tx_align") {
      parse_bool_arg(key, value, parsed.enable_tx_block_alignment, logger);
      continue;
    }
    if (key == "rx_align") {
      parse_bool_arg(key, value, parsed.enable_rx_block_alignment, logger);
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

void ocudu::write_iio_packet_header(span<ci16_t> buffer, baseband_gateway_timestamp ts)
{
  ocudu_assert(buffer.size() >= iio_header_length,
               "Buffer of {} samples is too small to hold a {}-sample header",
               buffer.size(),
               iio_header_length);

  // The header is laid out as eight 32-bit words over the first eight ci16_t values.
  span<uint32_t> header(reinterpret_cast<uint32_t*>(buffer.data()), iio_header_length);

  // Copy the sync words.
  std::copy(iio_header_words.begin(), iio_header_words.end(), header.begin());
  // Copy the timestamp.
  uint64_t ts_value = ts;
  std::memcpy(&header[iio_header_words.size()], &ts_value, sizeof(ts_value));
}

expected<baseband_gateway_timestamp> ocudu::parse_iio_packet_header(span<const ci16_t> block)
{
  ocudu_assert(block.size() >= iio_header_length,
               "Block of {} samples is too small to hold a {}-sample header",
               block.size(),
               iio_header_length);

  for (unsigned i_word = 0, nof_words = iio_header_words.size(); i_word != nof_words; ++i_word) {
    if (get_iio_header_word(block, i_word) != iio_header_words[i_word]) {
      return make_unexpected(default_error_t{});
    }
  }

  // The 64-bit timestamp follows the synchronization words, least significant word first.
  uint64_t ts_lsb = get_iio_header_word(block, iio_header_words.size());
  uint64_t ts_msb = get_iio_header_word(block, iio_header_words.size() + 1);
  return (ts_msb << 32U) | ts_lsb;
}

namespace fmt {

/// FMT formatter for RFIC descriptor.
template <>
struct formatter<rfic_descriptor> {
  template <typename ParseContext>
  auto parse(ParseContext& ctx)
  {
    return ctx.begin();
  }

  template <typename FormatContext>
  auto format(rfic_descriptor descriptor, FormatContext& ctx) const
  {
    return format_to(ctx.out(), "{}", descriptor.rfic);
  }
};
} // namespace fmt
