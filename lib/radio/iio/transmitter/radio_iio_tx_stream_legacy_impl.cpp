// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_iio_tx_stream_legacy_impl.h"

using namespace ocudu;

radio_iio_tx_stream_legacy_impl::radio_iio_tx_stream_legacy_impl(const stream_description& description,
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
  // TODO: look up cf-ad9361-dds-core-lpc on the context, locate the voltage0/voltage1 channels, enable them.

  // Ask the PHY device wrapper to program the TX port / LO / gain / bandwidth

  // Write sampling_frequency on this streaming device

  // Tune the kernel buffer count for network backends, then create the legacy iio_buffer with
  // iio_device_create_buffer(tx_device, nof_samples, false).
}

radio_iio_tx_stream_legacy_impl::~radio_iio_tx_stream_legacy_impl()
{
  // TODO: destroy the iio_buffer and disable the streaming channels.
}

void radio_iio_tx_stream_legacy_impl::transmit(const baseband_gateway_buffer_reader&        data,
                                          const baseband_gateway_transmitter_metadata& metadata)
{
  // TODO: serialize the metadata + timestamp + data samples into the iio_buffer

  // Throttled-poll the 0x80000088 register and emit UNDERFLOW events on the UNDERFLOW bit.
}

unsigned radio_iio_tx_stream_legacy_impl::get_buffer_size() const
{
  // TODO: return the configured block size in samples.
  return 0;
}

void radio_iio_tx_stream_legacy_impl::stop()
{
  // TODO: request a transition to STOP via the atomic FSM (the hot path will perform the buffer cancel).
}

void radio_iio_tx_stream_legacy_impl::wait_stop()
{
  // TODO: spin (with sleep) until the FSM reaches the STOP state set by the hot path.
}

bool radio_iio_tx_stream_legacy_impl::init_successful()
{
  return state.load() == tx_states::SUCCESSFUL_INIT;
}
