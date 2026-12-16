// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "../helpers/iio_helper_functions.h"
#include "../iio_constants.h"
#include "radio_iio_tx_stream.h"
#include "ocudu/support/error_handling.h"

using namespace ocudu;

namespace {

/// Concrete TX stream implementation for the libiio v0.x (legacy) API.
class radio_iio_tx_stream_legacy_impl : public radio_iio_tx_stream
{
public:
  /// \brief Constructs a legacy-API IIO transmit stream.
  /// \param[in] description  Stream configuration parameters.
  /// \param[in] dependencies Stream implementation dependencies.
  radio_iio_tx_stream_legacy_impl(const stream_description& description, const stream_dependencies& dependencies);

  ~radio_iio_tx_stream_legacy_impl() override;

  radio_iio_tx_stream_legacy_impl(const radio_iio_tx_stream_legacy_impl&)            = delete;
  radio_iio_tx_stream_legacy_impl& operator=(const radio_iio_tx_stream_legacy_impl&) = delete;
  radio_iio_tx_stream_legacy_impl(radio_iio_tx_stream_legacy_impl&&)                 = delete;
  radio_iio_tx_stream_legacy_impl& operator=(radio_iio_tx_stream_legacy_impl&&)      = delete;

private:
  // See interface for documentation.
  bool acquire_next_block(baseband_gateway_timestamp start_timestamp) override;

  // See interface for documentation.
  void cancel() override;

  /// Pending block flag (\c true if the current block has not been pushed yet).
  bool block_pending = false;
};

} // namespace

radio_iio_tx_stream_legacy_impl::radio_iio_tx_stream_legacy_impl(const stream_description&  description,
                                                                 const stream_dependencies& dependencies) :
  radio_iio_tx_stream(description, dependencies)
{
  // Acquire Tx streaming device.
  tx_device = iio_device_find(&dependencies.context, description.device_name);
  if (tx_device == nullptr) {
    logger.error("[IIO] Couldn't find the TX streaming device '{}'", description.device_name);
    return;
  }
  logger.debug("[IIO] Found new '{}' TX streaming device", description.device_name);

  // Adjust the number of Tx channels of the current stream.
  tx_i.resize(nof_tx_ports, nullptr);
  tx_q.resize(nof_tx_ports, nullptr);

  // Initialize Tx streaming IIO channel(s).
  for (unsigned i = 0, e = nof_tx_ports; i != e; ++i) {
    tx_i[i] = find_stream_channel(i * port_channels_offset);
    if (tx_i[i] == nullptr) {
      logger.error("[IIO] Couldn't get I-channel for TX streaming device '{}' and port {}", description.device_name, i);
      return;
    }

    tx_q[i] = find_stream_channel(i * port_channels_offset + 1u);
    if (tx_q[i] == nullptr) {
      logger.error("[IIO] Couldn't get Q-channel for TX streaming device '{}' and port {}", description.device_name, i);
      return;
    }

    // Enable the TX streaming channel.
    ::iio_channel_enable(tx_i[i]);
    ::iio_channel_enable(tx_q[i]);
    logger.debug("[IIO] channel {} enabled successfully for streaming device '{}'", i, description.device_name);
  }

  // TODO: execute only for network or usb backends (requires passing type of backend)?
  // Tune the kernel buffer count (optimized for network backends).
  static constexpr unsigned nof_kernel_buffers = 32;
  ::iio_device_set_kernel_buffers_count(tx_device, nof_kernel_buffers);

  // TODO: check if 'nof_buffer_blocks' needs to be made configurable.
  // Create an IIO buffer for the Tx stream.
  constexpr unsigned nof_buffer_blocks = 1;
  size_t             nof_samples       = static_cast<size_t>(iio_header_length + nof_buffer_blocks * tx_buffer_size);
  tx_buffer                            = ::iio_device_create_buffer(tx_device, nof_samples, /*cyclic=*/false);
  if (tx_buffer == nullptr) {
    logger.error("[IIO] Unable to create a Tx streamer for device '{}' [buffer size={}, cyclic={}]",
                 description.device_name,
                 nof_samples,
                 false);
    return;
  }
  logger.debug("[IIO] Created Tx streamer for device '{}' [buffer size={}, cyclic={}]",
               description.device_name,
               nof_samples,
               false);

  // The sample size must match a single complex int16 sample (one I and one Q 16-bit component).
  // TODO: this is the current SISO limitation. For MIMO the sample size is twice of this.
  ssize_t sample_size = ::iio_device_get_sample_size(tx_device);
  report_error_if_not(sample_size == sizeof(ci16_t),
                      "[IIO] Unexpected TX sample size of '{}' bytes (expected {}).",
                      sample_size,
                      sizeof(ci16_t));

  tx_sample_size = sizeof(ci16_t);

  state.store(tx_states::successful_init);
}

radio_iio_tx_stream_legacy_impl::~radio_iio_tx_stream_legacy_impl()
{
  // Destroy Tx streamer (buffer).
  if (tx_buffer) {
    ::iio_buffer_destroy(tx_buffer);
    logger.debug("[IIO] Tx streamer (buffer) destroyed successfully");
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

bool radio_iio_tx_stream_legacy_impl::acquire_next_block(baseband_gateway_timestamp start_timestamp)
{
  // Schedule Tx buffer.
  if (block_pending) {
    ssize_t nbytes = ::iio_buffer_push(tx_buffer);
    block_pending  = false;
    if (nbytes < 0) {
      logger.error("[IIO] Failed to transmit the next TX block: {}", iio_err_to_str(static_cast<int>(nbytes)));
      return false;
    }
    ++blocks_since_poll;
  }
  block_pending = true;

  auto* block_start = static_cast<ci16_t*>(::iio_buffer_first(tx_buffer, tx_i[0]));

  // Provide the block payload (samples after the header) for the alignment_buffer to fill.
  alignment_buffer.load_block(span<ci16_t>(block_start + iio_header_length, tx_buffer_size), start_timestamp);

  // Set the packet timestamp.
  write_iio_packet_header(span<ci16_t>(block_start, iio_header_length), start_timestamp);

  return true;
}

void radio_iio_tx_stream_legacy_impl::cancel()
{
  if (tx_buffer != nullptr) {
    ::iio_buffer_cancel(tx_buffer);
  }
}

std::unique_ptr<radio_iio_tx_stream>
ocudu::create_iio_tx_stream(const radio_iio_tx_stream::stream_description&  description,
                            const radio_iio_tx_stream::stream_dependencies& dependencies)
{
  auto stream = std::make_unique<radio_iio_tx_stream_legacy_impl>(description, dependencies);
  if (stream == nullptr || !stream->is_init_successful()) {
    return nullptr;
  }
  return stream;
}
