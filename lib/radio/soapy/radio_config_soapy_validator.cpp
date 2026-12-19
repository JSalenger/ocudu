// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_config_soapy_validator.h"
#include "radio_soapy_args.h"
#include "ocudu/adt/format.h"
#include "ocudu/adt/span.h"
#include <cmath>

using namespace ocudu;

static bool validate_channel(const radio_configuration::channel& channel, bool is_tx)
{
  const char* dir = is_tx ? "TX" : "RX";

  if (!std::isnormal(channel.freq.center_frequency_Hz) || channel.freq.center_frequency_Hz < 0.0) {
    fmt::print("{} center frequency must be a positive finite value.\n", dir);
    return false;
  }

  if (channel.freq.lo_frequency_Hz != 0.0) {
    fmt::print("{} LO frequency offsets are not supported by the SoapySDR radio.\n", dir);
    return false;
  }

  if (std::isnan(channel.gain_dB) || std::isinf(channel.gain_dB)) {
    fmt::print("{} gain must not be NAN nor infinite.\n", dir);
    return false;
  }

  if (!soapy_parse_args(channel.args).has_value()) {
    fmt::print("{} channel arguments '{}' format is invalid. Expected key=value pairs separated by commas.\n",
               dir,
               channel.args);
    return false;
  }

  return true;
}

static bool validate_streams(span<const radio_configuration::stream> streams, bool is_tx)
{
  for (const radio_configuration::stream& stream : streams) {
    if (stream.channels.empty()) {
      fmt::print("{} streams must have at least one channel.\n", is_tx ? "TX" : "RX");
      return false;
    }

    for (const radio_configuration::channel& channel : stream.channels) {
      if (!validate_channel(channel, is_tx)) {
        return false;
      }
    }

    if (!soapy_parse_args(stream.args).has_value()) {
      fmt::print("{} stream arguments '{}' format is invalid. Expected key=value pairs separated by commas.\n",
                 is_tx ? "TX" : "RX",
                 stream.args);
      return false;
    }
  }

  return true;
}

bool radio_config_soapy_config_validator::is_configuration_valid(const radio_configuration::radio& config) const
{
  if (config.tx_streams.empty() || config.tx_streams.size() != config.rx_streams.size()) {
    fmt::print("The SoapySDR radio requires the same non-zero number of TX and RX streams.\n");
    return false;
  }

  if (!std::isnormal(config.sampling_rate_Hz) || config.sampling_rate_Hz <= 0.0) {
    fmt::print("The sampling rate must be a positive finite value.\n");
    return false;
  }

  if (!soapy_parse_args(config.args).has_value()) {
    fmt::print("Device arguments '{}' format is invalid. Expected key=value pairs separated by commas.\n", config.args);
    return false;
  }

  for (unsigned i = 0, e = config.tx_streams.size(); i != e; ++i) {
    if (config.tx_streams[i].channels.size() != config.rx_streams[i].channels.size()) {
      fmt::print("TX and RX stream {} must have the same number of channels.\n", i);
      return false;
    }
  }

  return validate_streams(config.tx_streams, true) && validate_streams(config.rx_streams, false);
}
