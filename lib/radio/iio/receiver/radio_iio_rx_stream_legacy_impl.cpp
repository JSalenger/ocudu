// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_iio_rx_stream.h"
#include "ocudu/gateways/baseband/buffer/baseband_gateway_buffer_writer.h"
#include "ocudu/radio/radio_event_notifier.h"

using namespace ocudu;

namespace {

/// RX stream implementation for the libiio v0.x (legacy) API.
class radio_iio_rx_stream_legacy_impl : public radio_iio_rx_stream
{
public:
  /// \brief Constructs a legacy-API IIO receive stream.
  /// \param[in] description  - Stream configuration parameters.
  /// \param[in] dependencies - Stream implementation dependencies.
  radio_iio_rx_stream_legacy_impl(const stream_description& description, const stream_dependencies& dependencies);

  ~radio_iio_rx_stream_legacy_impl() override;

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
};

radio_iio_rx_stream_legacy_impl::radio_iio_rx_stream_legacy_impl(const stream_description&  description,
                                                                 const stream_dependencies& dependencies) :
  radio_iio_rx_stream(description, dependencies)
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

} // namespace

std::unique_ptr<radio_iio_rx_stream>
ocudu::create_iio_rx_stream(const radio_iio_rx_stream::stream_description&  description,
                            const radio_iio_rx_stream::stream_dependencies& dependencies)
{
  auto stream = std::make_unique<radio_iio_rx_stream_legacy_impl>(description, dependencies);
  if (stream == nullptr || !stream->init_successful()) {
    return nullptr;
  }
  return stream;
}
