// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_iio_rx_stream_legacy_impl.h"

using namespace ocudu;

radio_iio_rx_stream_legacy_impl::radio_iio_rx_stream_legacy_impl(const stream_description& description,
                                                                 radio_event_notifier&     notifier_,
                                                                 ocudulog::basic_logger&   logger_) :
  bw_Hz(description.bw_Hz),
  srate_Hz(description.srate_Hz),
  lo_freq_Hz(description.lo_freq_Hz),
  rf_port_id(description.rf_port_id),
  iio_stream_type(description.iio_stream_type),
  context(description.context),
  phy_device(description.phy_device),
  notifier(notifier_),
  logger(logger_)
{
  // TODO: look up cf-ad9361-lpc on the context, locate the voltage0/voltage1 channels and enable them.

  // Ask the PHY device wrapper to program the RX port / LO / gain / bandwidth, also write sampling_frequency
  // on this streaming device (required by AD9361 in addition to the PHY device).

  // Create the legacy iio_buffer with iio_device_create_buffer(rx_device, nof_samples, false).
}

radio_iio_rx_stream_legacy_impl::~radio_iio_rx_stream_legacy_impl()
{
  // TODO: destroy the iio_buffer and disable the streaming channels.
}

baseband_gateway_receiver::metadata radio_iio_rx_stream_legacy_impl::receive(baseband_gateway_buffer_writer& data)
{
  // TODO: refill the iio_buffer, parse the IIO_HEADER_LENGTH metadata header (sync words + 64-bit timestamp).

  // Copy IQ samples into data through an alignment buffer that bridges fixed iio block size and arbitrary caller size.

  // Emit OVERFLOW events? (on short refills?).
  return {};
}

unsigned radio_iio_rx_stream_legacy_impl::get_buffer_size() const
{
  // TODO: return the configured block size in samples (currently a hard-coded 7680 + IIO_HEADER_LENGTH).
  return 0;
}

void radio_iio_rx_stream_legacy_impl::start(baseband_gateway_timestamp init_time)
{
  // TODO: arm the iio buffer for streaming, transition FSM to STREAMING, store init_time as base offset.
}

void radio_iio_rx_stream_legacy_impl::stop()
{
  // TODO: request a transition to STOP via the atomic FSM (the hot path will perform the buffer cancel).
}

void radio_iio_rx_stream_legacy_impl::wait_stop()
{
  // TODO: spin (with sleep) until the FSM reaches the STOP state set by the hot path.
}

bool radio_iio_rx_stream_legacy_impl::init_successful()
{
  return state.load() == rx_states::SUCCESSFUL_INIT;
}
