// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_session_iio_impl.h"
#include "helpers/iio_helper_functions.h"

using namespace ocudu;

radio_session_iio_impl::radio_session_iio_impl(const radio_configuration::radio& radio_config,
                                               task_executor&                    async_executor_,
                                               radio_event_notifier&             notifier_) :
  async_executor(async_executor_), notifier(notifier_), logger(ocudulog::fetch_basic_logger("RF"))
{
  // TODO: parse radio_config.args for rfic_type / backend, create the IIO context (selecting between the v0
  // iio_create_context_from_uri path and the v1 iio_create_context path at compile time), instantiate the
  // shared radio_iio_phy_device, build a tx_port_map / rx_port_map from the configured streams, instantiate
  // one radio_iio_device per stream wired to the shared phy_device, and transition the FSM to SUCCESSFUL_INIT
  // only when every step succeeded.
}

radio_session_iio_impl::~radio_session_iio_impl()
{
  // Streams and devices destructors should release their iio_buffer handles before the iio_context is destroyed.

  // Clean up the IIO context.
  iio_context_cleanup(context, logger);
}

baseband_gateway& radio_session_iio_impl::get_baseband_gateway(unsigned stream_id)
{
  ocudu_assert(stream_id < devices.size(),
               "Stream identifier (i.e., {}) exceeds the number of baseband gateways (i.e., {})",
               stream_id,
               devices.size());
  return *devices[stream_id];
}

baseband_gateway_timestamp radio_session_iio_impl::read_current_time()
{
  // TODO: return a software-maintained sample-time counter or, on Path B with the Zynq custom HDL, the
  // hardware time read via mmap of the timestamping register.
  return 0;
}

void radio_session_iio_impl::start(baseband_gateway_timestamp init_time)
{
  // TODO: arm every rx stream at init_time, prime every tx stream, transition the FSM to STREAMING.
}

void radio_session_iio_impl::stop()
{
  // TODO: request stop on every device, transition the FSM to STOP, join async tasks.
}

bool radio_session_iio_impl::set_tx_gain(unsigned port_idx, double gain_dB)
{
  // TODO: resolve port_idx through tx_port_map and delegate to phy_device->set_tx_gain(channel, gain_dB).
  return false;
}

bool radio_session_iio_impl::set_rx_gain(unsigned port_idx, double gain_dB)
{
  // TODO: resolve port_idx through rx_port_map and delegate to phy_device->set_rx_gain(channel, gain_dB).
  return false;
}

bool radio_session_iio_impl::set_tx_freq(unsigned stream_id, double center_freq_Hz)
{
  // TODO: delegate to phy_device->set_tx_lo_freq(center_freq_Hz) (every channel in a stream shares the LO).
  return false;
}

bool radio_session_iio_impl::set_rx_freq(unsigned stream_id, double center_freq_Hz)
{
  // TODO: delegate to phy_device->set_rx_lo_freq(center_freq_Hz) (every channel in a stream shares the LO).
  return false;
}
