// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "../iio_constants.h"
#include "iio_helper_functions.h"
#include "ocudu/adt/to_array.h"
#include "ocudu/support/ocudu_assert.h"
#include <algorithm>
#include <charconv>
#include <cstring>
#include <optional>
#include <regex>
#include <vector>

using namespace ocudu;

namespace {

/// RFIC descriptor storing IIO-defined names.
struct rfic_descriptor {
  /// IIO-defined name of the supported RFIC, e.g. ad9361.
  const char* rfic = nullptr;
  /// IIO-defined name of the TX streaming device corresponding to the supported RFIC.
  const char* tx_streamer = nullptr;
  /// IIO-defined name of the RX streaming device corresponding to the supported RFIC.
  const char* rx_streamer = nullptr;
};

/// Device argument given as a key-value pair.
struct iio_arg {
  /// Argument key.
  std::string key;
  /// Argument value.
  std::string value;
};

} // namespace

/// FMT formatter for RFIC descriptor.
template <>
struct fmt::formatter<rfic_descriptor> {
  template <typename ParseContext>
  auto parse(ParseContext& ctx)
  {
    return ctx.begin();
  }

  template <typename FormatContext>
  auto format(const rfic_descriptor& descriptor, FormatContext& ctx) const
  {
    return format_to(ctx.out(), "{}", descriptor.rfic);
  }
};

/// IIO-defined names of the supported RFIC types. Only AD936x RFIC devices are supported.
static constexpr auto supported_rfics = to_array<rfic_descriptor>(
    {rfic_descriptor{.rfic = "ad9361", .tx_streamer = "cf-ad9361-dds-core-lpc", .rx_streamer = "cf-ad9361-lpc"}});

/// Returns the descriptor of the given RFIC type, or \c nullptr if the RFIC type is not supported.
static const rfic_descriptor* find_rfic_descriptor(std::string_view rfic_type)
{
  auto it = std::find_if(supported_rfics.begin(), supported_rfics.end(), [rfic_type](const rfic_descriptor& supported) {
    return rfic_type == supported.rfic;
  });
  if (it == supported_rfics.end()) {
    return nullptr;
  }

  return &*it;
}

bool ocudu::check_iio_rfic_support(std::string_view rfic_type)
{
  return find_rfic_descriptor(rfic_type) != nullptr;
}

void ocudu::list_supported_iio_rfic()
{
  // Print supported RFIC types.
  fmt::println("Supported IIO device types: {}", fmt::join(supported_rfics, ", "));
}

std::optional<const char*> ocudu::get_iio_tx_streamer_name(std::string_view rfic_type)
{
  const rfic_descriptor* descriptor = find_rfic_descriptor(rfic_type);
  if (descriptor == nullptr) {
    return std::nullopt;
  }

  return descriptor->tx_streamer;
}

std::optional<const char*> ocudu::get_iio_rx_streamer_name(std::string_view rfic_type)
{
  const rfic_descriptor* descriptor = find_rfic_descriptor(rfic_type);
  if (descriptor == nullptr) {
    return std::nullopt;
  }

  return descriptor->rx_streamer;
}

::iio_device* ocudu::iio_device_find(const ::iio_context* context, const std::string& device)
{
  return ::iio_context_find_device(context, device.data());
}

std::string ocudu::get_iio_channel_name(std::string_view channel_type, unsigned channel_id)
{
  return fmt::format("{}{}", channel_type, channel_id);
}

expected<::iio_channel*, std::string>
ocudu::find_channel(const ::iio_device* device, const std::string& chn_id, bool is_tx)
{
  ::iio_channel* channel = ::iio_device_find_channel(device, chn_id.c_str(), is_tx);
  if (channel == nullptr) {
    return make_unexpected(
        fmt::format("[IIO] Couldn't find the PHY device {} channel '{}'", is_tx ? "TX" : "RX", chn_id));
  }

  return channel;
}

expected<::iio_channel*, std::string>
ocudu::find_voltage_channel(const ::iio_device* device, unsigned index, bool is_tx)
{
  return find_channel(device, get_iio_channel_name("voltage", index), is_tx);
}

expected<::iio_channel*, std::string>
ocudu::find_altvoltage_channel(const ::iio_device* device, unsigned index, bool is_tx)
{
  return find_channel(device, get_iio_channel_name("altvoltage", index), is_tx);
}

/// Parses an indexed port key like tx_port<N>/rx_port<N>, returning the port index on match.
static std::optional<unsigned> match_indexed_port(std::string_view key, std::string_view prefix)
{
  if (key.compare(0, prefix.size(), prefix) != 0) {
    return std::nullopt;
  }

  std::string_view suffix = key.substr(prefix.size());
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

/// Splits the device arguments string into key-value pairs, in order of appearance.
static std::vector<iio_arg> split_iio_args(std::string_view args)
{
  // The validator already enforces the key=value(,key=value)* format, so args can be iterated token by token.
  static const std::regex token_regex(R"(([a-zA-Z_][a-zA-Z_0-9]*)=([A-Za-z0-9_:./\-]+))");
  // Indices of the key and value sub-matches of the token regular expression.
  static constexpr unsigned key_submatch   = 1;
  static constexpr unsigned value_submatch = 2;

  std::vector<iio_arg> tokens;
  for (auto it  = std::cregex_iterator(args.data(), args.data() + args.size(), token_regex),
            end = std::cregex_iterator();
       it != end;
       ++it) {
    tokens.push_back(iio_arg{.key = (*it)[key_submatch].str(), .value = (*it)[value_submatch].str()});
  }

  return tokens;
}

/// Returns the value of the last argument with the given key, or \c std::nullopt if the key is not present.
static std::optional<std::string> find_iio_arg(span<const iio_arg> tokens, std::string_view key)
{
  auto it = std::find_if(tokens.rbegin(), tokens.rend(), [key](const iio_arg& token) { return token.key == key; });
  if (it == tokens.rend()) {
    return std::nullopt;
  }

  return it->value;
}

/// \brief Parses a boolean argument.
///
/// Returns \c default_value when the key is not present or when its value is not a valid boolean.
static bool
parse_bool_arg(span<const iio_arg> tokens, std::string_view key, bool default_value, ocudulog::basic_logger& logger)
{
  std::optional<std::string> value = find_iio_arg(tokens, key);
  if (!value) {
    return default_value;
  }

  if (*value == "1" || *value == "true" || *value == "on") {
    return true;
  }
  if (*value == "0" || *value == "false" || *value == "off") {
    return false;
  }

  logger.warning("[IIO] Ignoring invalid value '{}' for argument '{}'.", *value, key);
  return default_value;
}

/// Collects the RF ports given by the indexed arguments with the given prefix (e.g. tx_port<N>), keyed by index.
static std::unordered_map<unsigned, std::string> parse_port_args(span<const iio_arg> tokens, std::string_view prefix)
{
  std::unordered_map<unsigned, std::string> ports;
  for (const iio_arg& token : tokens) {
    if (std::optional<unsigned> port_index = match_indexed_port(token.key, prefix)) {
      ports[*port_index] = token.value;
    }
  }

  return ports;
}

/// Returns true if the given key is one of the known device argument keys.
static bool is_known_iio_arg_key(std::string_view key)
{
  static constexpr auto known_keys =
      to_array<std::string_view>({"backend", "rfic_type", "metrics", "tx_align", "rx_align"});

  if (std::find(known_keys.begin(), known_keys.end(), key) != known_keys.end()) {
    return true;
  }

  return match_indexed_port(key, "tx_port").has_value() || match_indexed_port(key, "rx_port").has_value();
}

/// Logs a warning for every argument whose key is unknown.
static void warn_unknown_iio_args(span<const iio_arg> tokens, ocudulog::basic_logger& logger)
{
  for (const iio_arg& token : tokens) {
    if (!is_known_iio_arg_key(token.key)) {
      logger.warning("[IIO] Ignoring unknown argument key '{}' in device args.", token.key);
    }
  }
}

iio_args_t ocudu::parse_iio_args(std::string_view args, ocudulog::basic_logger& logger)
{
  std::vector<iio_arg> tokens = split_iio_args(args);
  warn_unknown_iio_args(tokens, logger);

  return iio_args_t{.backend                   = find_iio_arg(tokens, "backend").value_or(std::string()),
                    .rfic_type                 = find_iio_arg(tokens, "rfic_type").value_or(std::string()),
                    .tx_ports                  = parse_port_args(tokens, "tx_port"),
                    .rx_ports                  = parse_port_args(tokens, "rx_port"),
                    .enable_metrics            = parse_bool_arg(tokens, "metrics", /*default_value=*/false, logger),
                    .enable_tx_block_alignment = parse_bool_arg(tokens, "tx_align", /*default_value=*/true, logger),
                    .enable_rx_block_alignment = parse_bool_arg(tokens, "rx_align", /*default_value=*/true, logger)};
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
  // Ratio between the sampling rate and the analog bandwidth (e.g. 30.72 MHz of sampling rate for 20 MHz).
  static constexpr double srate_to_bw_ratio = 1.536;

  // TODO: validate that the resulting bandwidth is within the AD936x supported range and snap to a supported value.
  return srate_Hz / srate_to_bw_ratio;
}

std::string ocudu::iio_err_to_str(int err)
{
  // Maximum length of the error description, including the null terminator.
  static constexpr unsigned max_err_str_length = 256;

  char err_char[max_err_str_length];
  ::iio_strerror(-err, err_char, sizeof(err_char));
  return std::string(err_char);
}

void ocudu::write_iio_packet_header(span<ci16_t> buffer, baseband_gateway_timestamp ts)
{
  ocudu_assert(buffer.size() >= iio_header_length,
               "Buffer of {} samples is too small to hold a {}-sample header",
               buffer.size(),
               iio_header_length);

  // The header is laid out as eight 32-bit words over the first eight ci16_t values. The samples are reinterpreted as
  // words because the FPGA defines the header in 32-bit words.
  span<uint32_t> header(reinterpret_cast<uint32_t*>(buffer.data()), iio_header_length);

  // Copy the sync words.
  std::copy(iio_header_words.begin(), iio_header_words.end(), header.begin());
  // Copy the timestamp.
  uint64_t ts_value = ts;
  std::memcpy(&header[iio_header_words.size()], &ts_value, sizeof(ts_value));
}

/// Returns true if the block starts with the packet header synchronization words.
static bool has_iio_sync_words(span<const ci16_t> block)
{
  for (unsigned i_word = 0, nof_words = iio_header_words.size(); i_word != nof_words; ++i_word) {
    if (get_iio_header_word(block, i_word) != iio_header_words[i_word]) {
      return false;
    }
  }

  return true;
}

expected<baseband_gateway_timestamp> ocudu::parse_iio_packet_header(span<const ci16_t> block)
{
  ocudu_assert(block.size() >= iio_header_length,
               "Block of {} samples is too small to hold a {}-sample header",
               block.size(),
               iio_header_length);

  if (!has_iio_sync_words(block)) {
    return make_unexpected(default_error_t{});
  }

  // Number of bits of a header word.
  static constexpr unsigned header_word_nof_bits = 32;

  // The 64-bit timestamp follows the synchronization words, least significant word first.
  uint64_t ts_lsb = get_iio_header_word(block, iio_header_words.size());
  uint64_t ts_msb = get_iio_header_word(block, iio_header_words.size() + 1);
  return (ts_msb << header_word_nof_bits) | ts_lsb;
}
