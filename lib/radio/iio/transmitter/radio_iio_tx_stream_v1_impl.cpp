// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_iio_tx_stream_v1_impl.h"

using namespace ocudu;

radio_iio_tx_stream_v1_impl::radio_iio_tx_stream_v1_impl(const stream_description& description,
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
  // TODO: look up cf-ad9361-dds-core-lpc on the context, locate the voltage0/voltage1 channels.

  // Ask the PHY device wrapper to program the TX port / LO / gain / bandwidth, also write sampling_frequency on this
  // streaming device.

  // Create the channels mask, enable channels into the mask.

  // Create the iio_buffer via iio_device_create_buffer(tx_device, &params, mask), then wrap it with
  // iio_buffer_create_stream(buf, num_blocks, block_size).
}

radio_iio_tx_stream_v1_impl::~radio_iio_tx_stream_v1_impl()
{
  // TODO: destroy stream, then buffer, then channels mask, in that order.
}

void radio_iio_tx_stream_v1_impl::transmit(const baseband_gateway_buffer_reader&        data,
                                           const baseband_gateway_transmitter_metadata& metadata)
{
  // TODO: iio_stream_get_next_block, write the IIO_HEADER_LENGTH metadata samples (sync words + uint64_t
  // timestamp written directly through a uint64_t alias).

  // Copy IQ samples through an alignment buffer.

  // Throttled-poll the 0x80000088 XRUN register and emit UNDERFLOW events on the UNDERFLOW bit.
}

unsigned radio_iio_tx_stream_v1_impl::get_buffer_size() const
{
  // TODO: return the configured block size in samples.
  return 0;
}

void radio_iio_tx_stream_v1_impl::stop()
{
  // TODO: request a transition to STOP via the atomic FSM (the hot path will perform the stream cancel).
}

void radio_iio_tx_stream_v1_impl::wait_stop()
{
  // TODO: spin (with sleep) until the FSM reaches the STOP state set by the hot path.
}

bool radio_iio_tx_stream_v1_impl::init_successful()
{
  return state.load() == tx_states::SUCCESSFUL_INIT;
}
