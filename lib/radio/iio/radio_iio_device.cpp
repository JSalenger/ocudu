// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_iio_device.h"

using namespace ocudu;

radio_iio_device::radio_iio_device(task_executor&          async_executor,
                                   radio_event_notifier&   notifier,
                                   const iio_dev_config&   config_,
                                   radio_iio_phy_device&   phy_device_,
                                   ocudulog::basic_logger& logger_) :
  config(config_), logger(logger_)
{
  // TODO: build the per-direction stream description like in the original code (sampling rate, bandwidth, LO, RF port,
  // context, phy_device handle) from config, instantiate the tx_stream and rx_stream implementation based on the libiio
  // version detected by CMake; apply the initial TX/RX gain via the PHY device wrapper, and transition state to
  // SUCCESSFUL_INIT only when every step succeeded.
}

bool radio_iio_device::is_successful() const
{
  // TODO: return true when both streams initialised and the FSM is in SUCCESSFUL_INIT.
  return false;
}

void radio_iio_device::stop()
{
  // TODO: request stop on tx_stream and rx_stream, then transition FSM to STOP.
}
