// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_soapy_impl.h"
#include "radio_soapy_args.h"
#include "radio_soapy_time.h"
#include <SoapySDR/Logger.h>
#include <algorithm>
#include <cmath>
#include <fmt/format.h>

using namespace ocudu;

namespace {

/// Converts the OCUDU log level to the SoapySDR one.
SoapySDRLogLevel to_soapy_log_level(ocudulog::basic_levels level)
{
  switch (level) {
    case ocudulog::basic_levels::debug:
      return SOAPY_SDR_DEBUG;
    case ocudulog::basic_levels::info:
      return SOAPY_SDR_INFO;
    case ocudulog::basic_levels::warning:
      return SOAPY_SDR_WARNING;
    case ocudulog::basic_levels::error:
      return SOAPY_SDR_ERROR;
    default:
      return SOAPY_SDR_WARNING;
  }
}

SoapySDR::Kwargs to_kwargs(const std::string& text)
{
  SoapySDR::Kwargs out;
  auto             parsed = soapy_parse_args(text);
  if (parsed) {
    for (const auto& kv : *parsed) {
      out[kv.first] = kv.second;
    }
  }
  return out;
}

} // namespace

radio_session_soapy_impl::radio_session_soapy_impl(const radio_configuration::radio& radio_config,
                                                   task_executor&                    async_executor,
                                                   radio_event_notifier&             notifier)
{
  SoapySDR_setLogLevel(to_soapy_log_level(radio_config.log_level));

  // Open the device.
  try {
    device = SoapySDR::Device::make(to_kwargs(radio_config.args));
  } catch (const std::exception& e) {
    fmt::print("Error: failed to open the SoapySDR device. {}\n", e.what());
    return;
  }
  if (device == nullptr) {
    fmt::print("Error: failed to open the SoapySDR device.\n");
    return;
  }

  sampling_rate_Hz  = radio_config.sampling_rate_Hz;
  has_hardware_time = device->hasHardwareTime();

  try {
    if (!configure_clock(radio_config.clock)) {
      return;
    }

    // Map the ports. The ports of each direction are numbered consecutively over the streams.
    for (unsigned stream_id = 0; stream_id != radio_config.tx_streams.size(); ++stream_id) {
      for (unsigned ch = 0; ch != radio_config.tx_streams[stream_id].channels.size(); ++ch) {
        tx_port_map.emplace_back(stream_id, ch);
      }
    }
    for (unsigned stream_id = 0; stream_id != radio_config.rx_streams.size(); ++stream_id) {
      for (unsigned ch = 0; ch != radio_config.rx_streams[stream_id].channels.size(); ++ch) {
        rx_port_map.emplace_back(stream_id, ch);
      }
    }

    // Configure the channels.
    unsigned port_idx = 0;
    for (const auto& stream : radio_config.tx_streams) {
      for (const auto& channel : stream.channels) {
        device->setSampleRate(SOAPY_SDR_TX, port_idx, sampling_rate_Hz);
        if (std::abs(device->getSampleRate(SOAPY_SDR_TX, port_idx) - sampling_rate_Hz) > 1.0) {
          fmt::print("Error: transmitter {} does not support the sampling rate {} Hz.\n", port_idx, sampling_rate_Hz);
          return;
        }
        if (!set_gain(SOAPY_SDR_TX, port_idx, channel.gain_dB) ||
            !set_freq(SOAPY_SDR_TX, port_idx, channel.freq.center_frequency_Hz) ||
            !apply_channel_args(SOAPY_SDR_TX, port_idx, channel.args)) {
          return;
        }
        ++port_idx;
      }
    }
    port_idx = 0;
    for (const auto& stream : radio_config.rx_streams) {
      for (const auto& channel : stream.channels) {
        device->setSampleRate(SOAPY_SDR_RX, port_idx, sampling_rate_Hz);
        if (std::abs(device->getSampleRate(SOAPY_SDR_RX, port_idx) - sampling_rate_Hz) > 1.0) {
          fmt::print("Error: receiver {} does not support the sampling rate {} Hz.\n", port_idx, sampling_rate_Hz);
          return;
        }
        if (!set_gain(SOAPY_SDR_RX, port_idx, channel.gain_dB) ||
            !set_freq(SOAPY_SDR_RX, port_idx, channel.freq.center_frequency_Hz) ||
            !apply_channel_args(SOAPY_SDR_RX, port_idx, channel.args)) {
          return;
        }
        ++port_idx;
      }
    }

    // With a shared antenna, the receiver uses the transmitter antenna.
    if (radio_config.tx_mode == radio_configuration::transmission_mode::same_port) {
      for (unsigned i = 0; i != std::min(tx_port_map.size(), rx_port_map.size()); ++i) {
        const std::string tx_antenna = device->getAntenna(SOAPY_SDR_TX, i);
        const auto        rx_list    = device->listAntennas(SOAPY_SDR_RX, i);
        if (std::find(rx_list.begin(), rx_list.end(), tx_antenna) != rx_list.end()) {
          device->setAntenna(SOAPY_SDR_RX, i, tx_antenna);
        }
      }
    }

    // Create the baseband gateways.
    unsigned nof_streams = std::min(radio_config.tx_streams.size(), radio_config.rx_streams.size());
    unsigned tx_first    = 0;
    unsigned rx_first    = 0;
    for (unsigned stream_id = 0; stream_id != nof_streams; ++stream_id) {
      radio_soapy_tx_stream::stream_description tx_desc;
      tx_desc.id                = stream_id;
      tx_desc.srate_Hz          = sampling_rate_Hz;
      tx_desc.args              = to_kwargs(radio_config.tx_streams[stream_id].args);
      tx_desc.has_hardware_time = has_hardware_time;
      for (unsigned ch = 0; ch != radio_config.tx_streams[stream_id].channels.size(); ++ch) {
        tx_desc.channels.push_back(tx_first + ch);
      }
      tx_first += radio_config.tx_streams[stream_id].channels.size();

      radio_soapy_rx_stream::stream_description rx_desc;
      rx_desc.id                = stream_id;
      rx_desc.srate_Hz          = sampling_rate_Hz;
      rx_desc.args              = to_kwargs(radio_config.rx_streams[stream_id].args);
      rx_desc.has_hardware_time = has_hardware_time;
      for (unsigned ch = 0; ch != radio_config.rx_streams[stream_id].channels.size(); ++ch) {
        rx_desc.channels.push_back(rx_first + ch);
      }
      rx_first += radio_config.rx_streams[stream_id].channels.size();

      bb_gateways.push_back(
          std::make_unique<radio_soapy_baseband_gateway>(*device, async_executor, notifier, tx_desc, rx_desc));
      if (!bb_gateways.back()->is_successful()) {
        fmt::print("Error: failed to set up the SoapySDR streams of stream {}.\n", stream_id);
        return;
      }
    }
  } catch (const std::exception& e) {
    fmt::print("Error: SoapySDR failure while configuring the radio. {}\n", e.what());
    return;
  }

  is_init_successful = true;
}

radio_session_soapy_impl::~radio_session_soapy_impl()
{
  // The streams must close before the device does.
  bb_gateways.clear();
  if (device != nullptr) {
    SoapySDR::Device::unmake(device);
    device = nullptr;
  }
}

bool radio_session_soapy_impl::configure_clock(const radio_configuration::clock_sources& clock)
{
  using source = radio_configuration::clock_sources::source;

  auto name_of = [](source s) -> std::string {
    switch (s) {
      case source::INTERNAL:
        return "internal";
      case source::EXTERNAL:
        return "external";
      case source::GPSDO:
        return "gpsdo";
      default:
        return "";
    }
  };

  if (clock.clock != source::DEFAULT) {
    const std::string name = name_of(clock.clock);
    const auto        list = device->listClockSources();
    if (std::find(list.begin(), list.end(), name) == list.end()) {
      fmt::print("Error: the SoapySDR device does not support the clock source '{}'.\n", name);
      return false;
    }
    device->setClockSource(name);
  }

  if (clock.sync != source::DEFAULT) {
    const std::string name = name_of(clock.sync);
    const auto        list = device->listTimeSources();
    if (std::find(list.begin(), list.end(), name) == list.end()) {
      fmt::print("Error: the SoapySDR device does not support the time source '{}'.\n", name);
      return false;
    }
    device->setTimeSource(name);
  }

  if (has_hardware_time) {
    device->setHardwareTime(0);
  }
  return true;
}

bool radio_session_soapy_impl::set_gain(int direction, unsigned port_idx, double gain_dB)
{
  try {
    device->setGain(direction, port_idx, gain_dB);
  } catch (const std::exception& e) {
    fmt::print("Error: setting the gain of port {}. {}\n", port_idx, e.what());
    return false;
  }
  return true;
}

bool radio_session_soapy_impl::set_freq(int direction, unsigned port_idx, double freq_Hz)
{
  try {
    device->setFrequency(direction, port_idx, freq_Hz);
  } catch (const std::exception& e) {
    fmt::print("Error: setting the frequency of port {}. {}\n", port_idx, e.what());
    return false;
  }
  return true;
}

bool radio_session_soapy_impl::apply_channel_args(int direction, unsigned port_idx, const std::string& args)
{
  auto parsed = soapy_parse_args(args);
  if (!parsed) {
    fmt::print("Error: invalid channel arguments '{}'.\n", args);
    return false;
  }
  try {
    for (const auto& kv : *parsed) {
      if (kv.first == "antenna") {
        device->setAntenna(direction, port_idx, kv.second);
      } else if (kv.first == "bandwidth") {
        device->setBandwidth(direction, port_idx, std::stod(kv.second));
      } else {
        fmt::print("Warning: port {} ignores the unsupported argument '{}'.\n", port_idx, kv.first);
      }
    }
  } catch (const std::exception& e) {
    fmt::print("Error: applying the arguments of port {}. {}\n", port_idx, e.what());
    return false;
  }
  return true;
}

bool radio_session_soapy_impl::set_tx_gain(unsigned port_idx, double gain_dB)
{
  if (port_idx >= tx_port_map.size()) {
    fmt::print("Error: transmit port index ({}) exceeds the number of ports ({}).\n", port_idx, tx_port_map.size());
    return false;
  }
  return set_gain(SOAPY_SDR_TX, port_idx, gain_dB);
}

bool radio_session_soapy_impl::set_rx_gain(unsigned port_idx, double gain_dB)
{
  if (port_idx >= rx_port_map.size()) {
    fmt::print("Error: receive port index ({}) exceeds the number of ports ({}).\n", port_idx, rx_port_map.size());
    return false;
  }
  return set_gain(SOAPY_SDR_RX, port_idx, gain_dB);
}

bool radio_session_soapy_impl::set_tx_freq(unsigned stream_id, double center_freq_Hz)
{
  bool found = false;
  for (unsigned port = 0; port != tx_port_map.size(); ++port) {
    if (tx_port_map[port].first == stream_id) {
      found = true;
      if (!set_freq(SOAPY_SDR_TX, port, center_freq_Hz)) {
        return false;
      }
    }
  }
  return found;
}

bool radio_session_soapy_impl::set_rx_freq(unsigned stream_id, double center_freq_Hz)
{
  bool found = false;
  for (unsigned port = 0; port != rx_port_map.size(); ++port) {
    if (rx_port_map[port].first == stream_id) {
      found = true;
      if (!set_freq(SOAPY_SDR_RX, port, center_freq_Hz)) {
        return false;
      }
    }
  }
  return found;
}

void radio_session_soapy_impl::start(baseband_gateway_timestamp init_time)
{
  for (auto& gw : bb_gateways) {
    gw->get_tx_stream().start();
  }
  for (auto& gw : bb_gateways) {
    gw->get_rx_stream().start(init_time);
  }
}

void radio_session_soapy_impl::stop()
{
  for (auto& gw : bb_gateways) {
    gw->get_tx_stream().stop();
  }
  for (auto& gw : bb_gateways) {
    gw->get_rx_stream().stop();
  }
}

baseband_gateway_timestamp radio_session_soapy_impl::read_current_time()
{
  if (has_hardware_time && device != nullptr) {
    return soapy_ns_to_samples(device->getHardwareTime(""), sampling_rate_Hz);
  }
  if (!bb_gateways.empty()) {
    return bb_gateways.front()->get_rx_stream().get_next_timestamp();
  }
  return 0;
}

std::unique_ptr<radio_session> radio_factory_soapy_impl::create(const radio_configuration::radio& config,
                                                                task_executor&                    async_task_executor,
                                                                radio_event_notifier&             notifier)
{
  auto session = std::make_unique<radio_session_soapy_impl>(config, async_task_executor, notifier);
  if (!session->is_successful()) {
    return nullptr;
  }
  return session;
}
