// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_iio_phy_device.h"

using namespace ocudu;

radio_iio_phy_device::radio_iio_phy_device(::iio_context* context_, ocudulog::basic_logger& logger_) : logger(logger_)
{
  // TODO: look up "ad9361-phy" on context_, save it into phy_device.
}

bool radio_iio_phy_device::is_successful() const
{
  // TODO: return true once the PHY device handle was located in the constructor.
  return false;
}

bool radio_iio_phy_device::set_sampling_rate(double srate_Hz)
{
  // TODO: write sampling_frequency on PHY voltage0 (both RX: 'output=false', and TX: 'output=true').
  return false;
}

bool radio_iio_phy_device::set_bandwidth(double bw_Hz)
{
  // TODO: write rf_bandwidth on PHY voltage0 (both RX: 'output=false', and TX: 'output=true').
  return false;
}

bool radio_iio_phy_device::set_tx_lo_freq(double freq_Hz)
{
  // TODO: write frequency on altvoltage1 (output=true).
  return false;
}

bool radio_iio_phy_device::set_rx_lo_freq(double freq_Hz)
{
  // TODO: write frequency on altvoltage0 (output=false).
  return false;
}

bool radio_iio_phy_device::set_tx_gain(unsigned channel, double gain_dB)
{
  // TODO: write hardwaregain on PHY voltage{channel} (output=true).
  return false;
}

bool radio_iio_phy_device::set_rx_gain(unsigned channel, double gain_dB)
{
  // TODO: write hardwaregain on PHY voltage{channel} (output=false).
  return false;
}

bool radio_iio_phy_device::set_tx_port(unsigned channel, const std::string& port_id)
{
  // TODO: write rf_port_select on PHY voltage{channel} (output=true) with the given port string.
  return false;
}

bool radio_iio_phy_device::set_rx_port(unsigned channel, const std::string& port_id)
{
  // TODO: write rf_port_select on PHY voltage{channel} (output=false) with the given port string.
  return false;
}
