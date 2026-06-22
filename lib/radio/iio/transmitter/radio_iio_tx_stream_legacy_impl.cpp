// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "../helpers/iio_helper_functions.h"
#include "../iio_metadata.h"
#include "../radio_iio_phy_device.h"
#include "radio_iio_tx_stream.h"
#include "ocudu/gateways/baseband/buffer/baseband_gateway_buffer_reader.h"
#include "ocudu/radio/radio_event_notifier.h"

using namespace ocudu;

constexpr unsigned IX_CHANNEL_OFFSET = 2;

namespace {

/// Concrete TX stream implementation for the libiio v0.x (legacy) API.
class radio_iio_tx_stream_legacy_impl : public radio_iio_tx_stream
{
public:
  /// \brief Constructs a legacy-API IIO transmit stream.
  /// \param[in] description  - Stream configuration parameters.
  /// \param[in] dependencies - Stream implementation dependencies.
  radio_iio_tx_stream_legacy_impl(const stream_description& description, const stream_dependencies& dependencies);

  ~radio_iio_tx_stream_legacy_impl() override;

  // See radio_iio_tx_stream / baseband_gateway_transmitter interfaces for documentation.
  void transmit(const baseband_gateway_buffer_reader&        data,
                const baseband_gateway_transmitter_metadata& metadata) override;

  // See interface for documentation.
  unsigned get_buffer_size() const override;

  // See interface for documentation.
  void stop() override;

  // See interface for documentation.
  void wait_stop() override;
};

radio_iio_tx_stream_legacy_impl::radio_iio_tx_stream_legacy_impl(const stream_description&  description,
                                                                 const stream_dependencies& dependencies) :
  radio_iio_tx_stream(description, dependencies)
{
  // Adjust the number of Tx channels of the current stream.
  tx_i.resize(nof_tx_ports);
  tx_q.resize(nof_tx_ports);

  // Acquire Tx streaming device.
  const char* rfic_type        = dependencies.phy_device.get_rfic_type();
  const char* tx_streamer_name = get_iio_tx_streamer_name(rfic_type);
  tx_device                    = iio_device_find(&dependencies.context, tx_streamer_name);
  if (tx_device == nullptr) {
    logger.error("[IIO] No Tx streaming IIO devices found.");
    return;
  }
  logger.debug("[IIO] Found new '{}' Tx.", tx_streamer_name);

  // TODO: check if programming the sampling rate of the Tx streamer is really required. If not, parameter might go away
  // from description.

  // Initialize Tx streaming IIO channel(s).
  for (unsigned i = 0, e = nof_tx_ports; i != e; ++i) {
    auto tx_channel_i = find_voltage_channel(tx_device, i * IX_CHANNEL_OFFSET, true);
    if (!tx_channel_i.has_value()) {
      tx_channel_i = find_altvoltage_channel(tx_device, i * IX_CHANNEL_OFFSET);
      if (tx_channel_i == nullptr) {
        logger.error("[IIO] Couldn't get I-channel for IIO device type {} and Tx channel {}.", rfic_type, i);
        return;
      }
    }
    tx_i[i] = *tx_channel_i;

    auto tx_channel_q = find_voltage_channel(tx_device, i * IX_CHANNEL_OFFSET + 1, true);
    if (!tx_channel_q.has_value()) {
      tx_channel_q = find_altvoltage_channel(tx_device, i * IX_CHANNEL_OFFSET + 1);
      if (!tx_channel_q.has_value()) {
        logger.error("[IIO] Couldn't get Q-channel for IIO device type {} and Tx channel {}.", rfic_type, i);
        return;
      }
    }
    tx_q[i] = *tx_channel_q;

    // Enable the TX streaming channel.
    ::iio_channel_enable(tx_i[i]);
    ::iio_channel_enable(tx_q[i]);
    logger.debug("[IIO] Tx streaming channel {} enabled succesfully for IIO device type {}.", i, rfic_type);
  }

  // TODO: execute only for network or usb backends (requires passing type of backend)?
  // Tune the kernel buffer count (optimized for network backends).
  ::iio_device_set_kernel_buffers_count(tx_device, 32);

  // TODO: check if 'NOF_BUFFER_BLOCKS' needs to be made configurable.
  // Create an IIO buffer for the Tx stream.
  constexpr unsigned NOF_BUFFER_BLOCKS = 1;
  size_t             nof_samples       = static_cast<size_t>(NOF_BUFFER_BLOCKS * tx_buffer_size);
  bool               cyclic_buff       = false;
  tx_buffer                            = ::iio_device_create_buffer(tx_device, nof_samples, cyclic_buff);
  if (tx_buffer == nullptr) {
    logger.error("[IIO] Unable to create a Tx streamer for IIO device type {} [buffer size={}, cyclic={}].",
                 rfic_type,
                 nof_samples,
                 cyclic_buff);
    return;
  }
  fmt::print("[IIO] Created Tx streamer for IIO device type {} [buffer size={}, cyclic={}].\n",
             rfic_type,
             nof_samples,
             cyclic_buff);

  // Retrieve the sample size from the IIO device.
  tx_sample_size = ::iio_device_get_sample_size(tx_device);
}

radio_iio_tx_stream_legacy_impl::~radio_iio_tx_stream_legacy_impl()
{
  // Destroy Tx streamer (buffer).
  if (tx_buffer) {
    ::iio_buffer_destroy(tx_buffer);
    logger.debug("[IIO] Tx streamer (buffer) destroyed succesfully.");
  }

  // Disable the Tx streaming channels.
  for (unsigned ix = 0, ix_last = tx_i.size(); ix != ix_last; ++ix) {
    if (tx_i[ix]) {
      ::iio_channel_disable(tx_i[ix]);
    }
    if (tx_q[ix]) {
      ::iio_channel_disable(tx_q[ix]);
    }
  }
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

} // namespace

std::unique_ptr<radio_iio_tx_stream>
ocudu::create_iio_tx_stream(const radio_iio_tx_stream::stream_description&  description,
                            const radio_iio_tx_stream::stream_dependencies& dependencies)
{
  auto stream = std::make_unique<radio_iio_tx_stream_legacy_impl>(description, dependencies);
  if (stream == nullptr || !stream->init_successful()) {
    return nullptr;
  }
  return stream;
}
