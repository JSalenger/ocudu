// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_iio_rx_stream_v1_impl.h"

using namespace ocudu;

radio_iio_rx_stream_v1_impl::radio_iio_rx_stream_v1_impl(const stream_description& description,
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
  // TODO: look up cf-ad9361-lpc on the context, locate the voltage0/voltage1 channels.

  // Ask the PHY device wrapper to program the RX port / LO / gain / bandwidth, also write sampling_frequency on this
  // streaming device, create the channels mask, enable channels into the mask.

  // Create the iio_buffer via iio_device_create_buffer(rx_device, &params, mask), then wrap it
  // with iio_buffer_create_stream(buf, num_blocks, block_size).
}

radio_iio_rx_stream_v1_impl::~radio_iio_rx_stream_v1_impl()
{
  // TODO: destroy stream, then buffer, then channels mask (in that order).
}

baseband_gateway_receiver::metadata radio_iio_rx_stream_v1_impl::receive(baseband_gateway_buffer_writer& data)
{
  // TODO: iio_stream_get_next_block, parse IIO_HEADER_LENGTH metadata samples (sync words + 64-bit  timestamp).

  // Copy IQ samples into data through an alignment buffer.

  // Emit OVERFLOW events when iio_device_reg_read of the 0x80000088 status register signals an XRUN bit.
  return {};
}

unsigned radio_iio_rx_stream_v1_impl::get_buffer_size() const
{
  // TODO: return the configured block size in samples.
  return 0;
}

void radio_iio_rx_stream_v1_impl::start(baseband_gateway_timestamp init_time)
{
  // TODO: enable the buffer, transition FSM to STREAMING, store init_time as base offset.
}

void radio_iio_rx_stream_v1_impl::stop()
{
  // TODO: request a transition to STOP via the atomic FSM (the hot path will perform the stream cancel).
}

void radio_iio_rx_stream_v1_impl::wait_stop()
{
  // TODO: spin (with sleep) until the FSM reaches the STOP state set by the hot path.
}

bool radio_iio_rx_stream_v1_impl::init_successful()
{
  return state.load() == rx_states::SUCCESSFUL_INIT;
}
