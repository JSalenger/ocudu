// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_iio_phy_device.h"
#include "helpers/iio_helper_functions.h"
#include "ocudu/adt/expected.h"
#include "ocudu/support/error_handling.h"

using namespace ocudu;

/// AD936x DMA status register address (shared between RX overflow and TX underflow indications).
constexpr uint32_t adi_axi_user_interface_status_register = 0x80000088;

/// RX overflow indication bit in the DMA status register.
constexpr uint32_t adi_rx_overflow_bit = 0x4;

/// TX underflow indication bit in the DMA status register.
constexpr uint32_t adi_tx_underflow_bit = 0x1;

namespace {

/// Helper struct aggregating input and output 'voltage' channels in the PHY device.
struct iio_txrx_channels {
  ::iio_channel* tx = nullptr;
  ::iio_channel* rx = nullptr;
};

} // namespace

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

radio_iio_phy_device::radio_iio_phy_device(::iio_context*          context_,
                                           const std::string&      rfic_type_,
                                           ocudulog::basic_logger& logger_) :
  rfic_type(rfic_type_), logger(logger_)
{
  // Check if the requested RFIC is supported and try to find a PHY device.
  if (!check_iio_rfic_support(rfic_type)) {
    fmt::print("[IIO] Unsupported RFIC type '{}'.\n", rfic_type);
    list_supported_iio_rfic();
    return;
  }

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
      iio_tx_lo_altvoltage_index, *lo_channel, "frequency", static_cast<long long>(freq_Hz), logger);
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
      iio_rx_lo_altvoltage_index, *lo_channel, "frequency", static_cast<long long>(freq_Hz), logger);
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
  return iio_attr_write_longlong_checked(channel, *tx_channel, "hardwaregain", gain, logger);
}

bool radio_iio_phy_device::set_rx_gain(unsigned channel, double gain_dB) const
{
  auto rx_channel = find_voltage_channel(phy_device, channel, false);
  if (!rx_channel.has_value()) {
    logger.warning("{}", rx_channel.error());
    return false;
  }

  // Make sure that the channel is not using an automatic AGC mode.
  if (!iio_attr_write_string_checked(channel, *rx_channel, "gain_control_mode", "manual", logger)) {
    return false;
  }

  return iio_attr_write_longlong_checked(channel, *rx_channel, "hardwaregain", static_cast<long long>(gain_dB), logger);
}

bool radio_iio_phy_device::set_tx_port(unsigned channel, const std::string& port_id) const
{
  auto tx_channel = find_voltage_channel(phy_device, channel, true);
  if (!tx_channel.has_value()) {
    logger.warning("{}", tx_channel.error());
    return false;
  }

  return iio_attr_write_string_checked(channel, *tx_channel, "rf_port_select", port_id, logger);
}

bool radio_iio_phy_device::set_rx_port(unsigned channel, const std::string& port_id) const
{
  auto rx_channel = find_voltage_channel(phy_device, channel, false);
  if (!rx_channel.has_value()) {
    logger.warning("{}", rx_channel.error());
    return false;
  }

  return iio_attr_write_string_checked(channel, *rx_channel, "rf_port_select", port_id, logger);
}

bool radio_iio_phy_device::is_rx_dma_overflow(::iio_device* rx_device) const
{
  uint32_t status = 0;
  if (::iio_device_reg_read(rx_device, adi_axi_user_interface_status_register, &status) != 0) {
    return false;
  }
  // Check the overflow bit.
  if ((status & adi_rx_overflow_bit) == 0) {
    return false;
  }

  // Clear the overflow bit and notify the event.
  ::iio_device_reg_write(rx_device, adi_axi_user_interface_status_register, status);
  return true;
}

bool radio_iio_phy_device::is_tx_dma_underflow(iio_device* tx_device) const
{
  uint32_t status = 0;
  if (::iio_device_reg_read(tx_device, adi_axi_user_interface_status_register, &status) != 0) {
    return false;
  }
  // Check the underflow bit.
  if ((status & adi_tx_underflow_bit) == 0) {
    return false;
  }

  // Clear the underflow bit and notify the event.
  ::iio_device_reg_write(tx_device, adi_axi_user_interface_status_register, status);
  return true;
}

bool radio_iio_phy_device::is_tx_packet_late() const
{
  // TODO: mmap the SRS AXI Controller register if the backend is 'local' and check the 'TX FIFO late' register.
  return false;
}
