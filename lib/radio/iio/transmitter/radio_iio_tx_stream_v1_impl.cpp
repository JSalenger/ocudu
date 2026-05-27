// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_iio_tx_stream.h"
#include "ocudu/gateways/baseband/buffer/baseband_gateway_buffer_reader.h"
#include "ocudu/radio/radio_event_notifier.h"

using namespace ocudu;

namespace {

/// Concrete TX stream implementation for the libiio v1.x API.
class radio_iio_tx_stream_v1_impl : public radio_iio_tx_stream
{
public:
  /// \brief Constructs a v1-API IIO transmit stream.
  /// \param[in] description  - Stream configuration parameters.
  /// \param[in] dependencies - Stream implementation dependencies.
  radio_iio_tx_stream_v1_impl(const stream_description& description, const stream_dependencies& dependencies);

  ~radio_iio_tx_stream_v1_impl() override;

  // See radio_iio_tx_stream / baseband_gateway_transmitter interfaces for documentation.
  void transmit(const baseband_gateway_buffer_reader&        data,
                const baseband_gateway_transmitter_metadata& metadata) override;

  // See interface for documentation.
  unsigned get_buffer_size() const override;

  // See interface for documentation.
  void stop() override;

  // See interface for documentation.
  void wait_stop() override;

private:
  /// IIO channel mask.
  ::iio_channels_mask* tx_mask = nullptr;
  /// IIO Tx stream wrapping the buffer.
  ::iio_stream* tx_stream = nullptr;
};

radio_iio_tx_stream_v1_impl::radio_iio_tx_stream_v1_impl(const stream_description&  description,
                                                         const stream_dependencies& dependencies) :
  radio_iio_tx_stream(description, dependencies)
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

} // namespace

std::unique_ptr<radio_iio_tx_stream>
ocudu::create_iio_tx_stream(const radio_iio_tx_stream::stream_description&  description,
                            const radio_iio_tx_stream::stream_dependencies& dependencies)
{
  auto stream = std::make_unique<radio_iio_tx_stream_v1_impl>(description, dependencies);
  if (stream == nullptr || !stream->init_successful()) {
    return nullptr;
  }
  return stream;
}
