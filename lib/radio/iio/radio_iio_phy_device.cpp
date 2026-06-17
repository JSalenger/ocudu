// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_iio_phy_device.h"
#include "helpers/iio_helper_functions.h"
#include "ocudu/adt/expected.h"
#include "ocudu/support/error_handling.h"

using namespace ocudu;

namespace {

/// Helper struct aggregating input and output 'voltage' channels in the PHY device.
struct iio_txrx_channels {
  ::iio_channel* tx = nullptr;
  ::iio_channel* rx = nullptr;
};

} // namespace

/// \brief Finds a channel with the given name in the PHY device.
///
/// \param[in] phy_device PHY device that owns the channel.
/// \param[in] chn_id     Channel name as expected by libiio (e.g. "voltage0").
/// \param[in] is_tx      Set to true to look up an output channel, false for an input channel.
/// \return A pointer to the channel on success, an error description otherwise.
static expected<::iio_channel*, std::string> find_channel(::iio_device* phy_device, const char* chn_id, bool is_tx)
{
  ::iio_channel* channel = ::iio_device_find_channel(phy_device, chn_id, is_tx);
  if (channel == nullptr) {
    return make_unexpected(
        fmt::format("[IIO] Couldn't find the PHY device {} channel '{}'", is_tx ? "TX" : "RX", chn_id));
  }

  return channel;
}

/// Finds a 'voltage' channel with the given index and direction in the PHY device.
static expected<::iio_channel*, std::string> find_voltage_channel(::iio_device* phy_device, unsigned index, bool is_tx)
{
  return find_channel(phy_device, fmt::format("voltage{}", index).c_str(), is_tx);
}

/// Finds the input and output 'voltage' channels with the given index in the PHY device.
static expected<iio_txrx_channels, std::string> find_voltage_channels(::iio_device* phy_device, unsigned index)
{
  auto tx_channel = find_voltage_channel(phy_device, index, true);
  if (!tx_channel.has_value()) {
    return make_unexpected(tx_channel.error());
  }

  auto rx_channel = find_voltage_channel(phy_device, index, false);
  if (!rx_channel.has_value()) {
    return make_unexpected(rx_channel.error());
  }

  return iio_txrx_channels{.tx = *tx_channel, .rx = *rx_channel};
}

/// Finds an 'altvoltage' channel with the given index in the PHY device.
static expected<::iio_channel*, std::string> find_altvoltage_channel(::iio_device* phy_device, unsigned index)
{
  // Both \c altvoltage LO channels are exposed as outputs (DDS) regardless of the RF direction they tune.
  return find_channel(phy_device, fmt::format("altvoltage{}", index).c_str(), true);
}

radio_iio_phy_device::radio_iio_phy_device(::iio_context*          context_,
                                           std::string_view        rfic_type,
                                           ocudulog::basic_logger& logger_) :
  logger(logger_)
{
  phy_device = ::iio_context_find_device(context_, fmt::format("{}-phy", rfic_type).c_str());
  report_fatal_error_if_not(phy_device, "[IIO] Couldn't find the '{}' PHY device", rfic_type);
}

// Rate and bandwidth are device-wide on the AD936x, channel 0 (according to libiio examples) covers the whole device.
static constexpr unsigned device_wide_channel = 0;

bool radio_iio_phy_device::set_sampling_rate(double srate_Hz) const
{
  // The sampling rate must be programmed on both the TX (output) and RX (input) PHY voltage channels.
  auto channels = find_voltage_channels(phy_device, device_wide_channel);
  if (!channels.has_value()) {
    logger.warning("{}", channels.error());
    return false;
  }

  const long long srate = static_cast<long long>(srate_Hz);
  if (!iio_attr_write_longlong_checked(device_wide_channel, channels->tx, "sampling_frequency", srate, logger)) {
    return false;
  }
  if (!iio_attr_write_longlong_checked(device_wide_channel, channels->rx, "sampling_frequency", srate, logger)) {
    return false;
  }

  return true;
}

bool radio_iio_phy_device::set_bandwidth(double bw_Hz) const
{
  // The analog bandwidth must be programmed on both the TX (output) and RX (input) PHY voltage channels.
  auto channels = find_voltage_channels(phy_device, device_wide_channel);
  if (!channels.has_value()) {
    logger.warning("{}", channels.error());
    return false;
  }

  const long long bw = static_cast<long long>(bw_Hz);
  if (!iio_attr_write_longlong_checked(device_wide_channel, channels->tx, "rf_bandwidth", bw, logger)) {
    return false;
  }
  if (!iio_attr_write_longlong_checked(device_wide_channel, channels->rx, "rf_bandwidth", bw, logger)) {
    return false;
  }

  return true;
}

bool radio_iio_phy_device::set_tx_lo_freq(double freq_Hz) const
{
  // AD936x \c altvoltage channel index carrying the TX local oscillator.
  constexpr unsigned iio_tx_lo_altvoltage_index = 1u;

  // The AD936x has a single TX local oscillator shared by every RF channel; it is tuned via the altvoltage1 output
  // channel regardless of the requested RF channel index.
  auto lo_channel = find_altvoltage_channel(phy_device, iio_tx_lo_altvoltage_index);
  if (!lo_channel.has_value()) {
    logger.warning("{}", lo_channel.error());
    return false;
  }

  return iio_attr_write_longlong_checked(
      iio_tx_lo_altvoltage_index, lo_channel.value(), "frequency", static_cast<long long>(freq_Hz), logger);
}

bool radio_iio_phy_device::set_rx_lo_freq(double freq_Hz) const
{
  // \brief AD936x \c altvoltage channel index carrying the RX local oscillator.
  constexpr unsigned iio_rx_lo_altvoltage_index = 0;

  // The AD936x has a single RX local oscillator shared by every RF channel; it is tuned via the altvoltage0 output
  // channel regardless of the requested RF channel index.
  auto lo_channel = find_altvoltage_channel(phy_device, iio_rx_lo_altvoltage_index);
  if (!lo_channel.has_value()) {
    logger.warning("{}", lo_channel.error());
    return false;
  }

  return iio_attr_write_longlong_checked(
      iio_rx_lo_altvoltage_index, lo_channel.value(), "frequency", static_cast<long long>(freq_Hz), logger);
}

bool radio_iio_phy_device::set_tx_gain(unsigned channel, double gain_dB) const
{
  auto tx_channel = find_voltage_channel(phy_device, channel, true);
  if (!tx_channel.has_value()) {
    logger.warning("{}", tx_channel.error());
    return false;
  }

  // The AD936x exposes the transmit gain as an attenuation in negative dB. To follow the ADI's convention, the
  // user-provided gain must be shifted by this amount so that the value programmed into \c hardwaregain represents the
  // attenuation.
  constexpr double iio_tx_gain_offset_dB = 89.0;

  const long long gain = static_cast<long long>(gain_dB - iio_tx_gain_offset_dB);
  return iio_attr_write_longlong_checked(channel, tx_channel.value(), "hardwaregain", gain, logger);
}

bool radio_iio_phy_device::set_rx_gain(unsigned channel, double gain_dB) const
{
  auto rx_channel = find_voltage_channel(phy_device, channel, false);
  if (!rx_channel.has_value()) {
    logger.warning("{}", rx_channel.error());
    return false;
  }

  return iio_attr_write_longlong_checked(
      channel, rx_channel.value(), "hardwaregain", static_cast<long long>(gain_dB), logger);
}

bool radio_iio_phy_device::set_tx_port(unsigned channel, const std::string& port_id) const
{
  auto tx_channel = find_voltage_channel(phy_device, channel, true);
  if (!tx_channel.has_value()) {
    logger.warning("{}", tx_channel.error());
    return false;
  }

  return iio_attr_write_string_checked(channel, tx_channel.value(), "rf_port_select", port_id, logger);
}

bool radio_iio_phy_device::set_rx_port(unsigned channel, const std::string& port_id) const
{
  auto rx_channel = find_voltage_channel(phy_device, channel, false);
  if (!rx_channel.has_value()) {
    logger.warning("{}", rx_channel.error());
    return false;
  }

  return iio_attr_write_string_checked(channel, rx_channel.value(), "rf_port_select", port_id, logger);
}
