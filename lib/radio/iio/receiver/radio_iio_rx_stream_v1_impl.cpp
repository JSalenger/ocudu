// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_iio_rx_stream.h"
#include "ocudu/gateways/baseband/buffer/baseband_gateway_buffer_writer.h"
#include "ocudu/radio/radio_event_notifier.h"

using namespace ocudu;

namespace {

/// Concrete RX stream implementation for the libiio v1.x API.
class radio_iio_rx_stream_v1_impl : public radio_iio_rx_stream
{
public:
  /// \brief Constructs a v1-API IIO receive stream.
  /// \param[in] description  - Stream configuration parameters.
  /// \param[in] dependencies - Stream implementation dependencies.
  radio_iio_rx_stream_v1_impl(const stream_description& description, const stream_dependencies& dependencies);

  ~radio_iio_rx_stream_v1_impl() override;

  // See radio_iio_rx_stream / baseband_gateway_receiver for documentation.
  metadata receive(baseband_gateway_buffer_writer& data) override;

  // See interface for documentation.
  unsigned get_buffer_size() const override;

  // See interface for documentation.
  void start(baseband_gateway_timestamp init_time) override;

  // See interface for documentation.
  void stop() override;

  // See interface for documentation.
  void wait_stop() override;

private:
  /// IIO channel mask.
  ::iio_channels_mask* rx_mask = nullptr;
  /// IIO Rx stream wrapping the buffer.
  ::iio_stream* rx_stream = nullptr;
};

radio_iio_rx_stream_v1_impl::radio_iio_rx_stream_v1_impl(const stream_description&  description,
                                                         const stream_dependencies& dependencies) :
  radio_iio_rx_stream(description, dependencies)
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

} // namespace

std::unique_ptr<radio_iio_rx_stream>
ocudu::create_iio_rx_stream(const radio_iio_rx_stream::stream_description&  description,
                            const radio_iio_rx_stream::stream_dependencies& dependencies)
{
  auto stream = std::make_unique<radio_iio_rx_stream_v1_impl>(description, dependencies);
  if (stream == nullptr || !stream->init_successful()) {
    return nullptr;
  }
  return stream;
}
