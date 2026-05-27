// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "iio_helper_functions.h"
#include <regex>
#include <set>

using namespace ocudu;

std::string ocudu::iio_get_channel_name(const std::string& channel_type, unsigned channel_id)
{
  return fmt::format("{}{}", channel_type, channel_id);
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

double ocudu::iio_srate_Hz_to_bw_Hz(double srate_Hz)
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
