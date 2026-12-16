// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "../helpers/iio_helper_functions.h"
#include "../iio_constants.h"
#include "radio_iio_tx_stream.h"
#include "ocudu/support/error_handling.h"

using namespace ocudu;

namespace {

/// Concrete TX stream implementation for the libiio v1.x API.
class radio_iio_tx_stream_v1_impl : public radio_iio_tx_stream
{
public:
  /// \brief Constructs a v1-API IIO transmit stream.
  /// \param[in] description  Stream configuration parameters.
  /// \param[in] dependencies Stream implementation dependencies.
  radio_iio_tx_stream_v1_impl(const stream_description& description, const stream_dependencies& dependencies);

  ~radio_iio_tx_stream_v1_impl() override;

  radio_iio_tx_stream_v1_impl(const radio_iio_tx_stream_v1_impl&)            = delete;
  radio_iio_tx_stream_v1_impl& operator=(const radio_iio_tx_stream_v1_impl&) = delete;
  radio_iio_tx_stream_v1_impl(radio_iio_tx_stream_v1_impl&&)                 = delete;
  radio_iio_tx_stream_v1_impl& operator=(radio_iio_tx_stream_v1_impl&&)      = delete;

private:
  // See interface for documentation.
  bool acquire_next_block(baseband_gateway_timestamp start_timestamp) override;

  // See interface for documentation.
  void cancel() override;

  /// IIO channel mask.
  ::iio_channels_mask* tx_mask = nullptr;
  /// IIO Tx stream wrapping the buffer.
  ::iio_stream* tx_stream = nullptr;
};

} // namespace

radio_iio_tx_stream_v1_impl::radio_iio_tx_stream_v1_impl(const stream_description&  description,
                                                         const stream_dependencies& dependencies) :
  radio_iio_tx_stream(description, dependencies)
{
  // Locate the TX streaming device.
  tx_device = iio_device_find(&context, description.device_name);
  if (tx_device == nullptr) {
    logger.error("[IIO] Couldn't find the TX streaming device '{}'", description.device_name);
    return;
  }
  logger.debug("[IIO] Found new '{}' TX streaming device", description.device_name);

  // Locate the I/Q channels.
  tx_i.resize(nof_tx_ports, nullptr);
  tx_q.resize(nof_tx_ports, nullptr);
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
  }

  // Create the channels mask and enable both I and Q channels into it.
  tx_mask = ::iio_create_channels_mask(::iio_device_get_channels_count(tx_device));
  if (tx_mask == nullptr) {
    logger.error("[IIO] Couldn't create the TX channels mask.");
    return;
  }
  ::iio_channel_enable(tx_i[0], tx_mask);
  ::iio_channel_enable(tx_q[0], tx_mask);

  // The sample size must match a single complex int16 sample (one I and one Q 16-bit component).
  // TODO: this is the current SISO limitation. For MIMO the sample size is twice of this.
  ssize_t sample_size = ::iio_device_get_sample_size(tx_device, tx_mask);
  report_error_if_not(sample_size == sizeof(ci16_t),
                      "[IIO] Unexpected TX sample size of '{}' bytes (expected {}).",
                      sample_size,
                      sizeof(ci16_t));

  tx_sample_size = sizeof(ci16_t);

  // Retrieve the device buffer and wrap it with a stream of fixed-size blocks (header plus payload).
  constexpr unsigned tx_buffer_index = 0;
  tx_buffer                          = ::iio_device_get_buffer(tx_device, tx_buffer_index);
  if (int err = ::iio_err(tx_buffer); err != 0) {
    logger.error("[IIO] Couldn't get the TX buffer: {}.", iio_err_to_str(err));
    tx_buffer = nullptr;
    return;
  }

  tx_stream = ::iio_buffer_create_stream(tx_buffer, iio_stream_nof_blocks, iio_header_length + tx_buffer_size, tx_mask);
  if (int err = ::iio_err(tx_stream); err != 0) {
    logger.error("[IIO] Couldn't create the TX stream: {}.", iio_err_to_str(err));
    tx_stream = nullptr;
    return;
  }

  state.store(tx_states::successful_init);
}

radio_iio_tx_stream_v1_impl::~radio_iio_tx_stream_v1_impl()
{
  // Destroy in reverse order of construction: stream, then channels mask.
  if (tx_stream != nullptr) {
    ::iio_stream_destroy(tx_stream);
  }
  if (tx_mask != nullptr) {
    ::iio_channels_mask_destroy(tx_mask);
  }
}

bool radio_iio_tx_stream_v1_impl::acquire_next_block(baseband_gateway_timestamp start_timestamp)
{
  // Fetching the next block enqueues the previously held block for transmission.
  const ::iio_block* block = ::iio_stream_get_next_block(tx_stream);
  if (int err = ::iio_err(block); err != 0) {
    logger.error("[IIO] Failed to obtain the next TX block: {}.", iio_err_to_str(err));
    return false;
  }
  ++blocks_since_poll;

  auto* block_start = static_cast<ci16_t*>(::iio_block_first(block, tx_i[0]));

  // Provide the block payload (samples after the header) for the alignment_buffer to fill.
  alignment_buffer.load_block(span<ci16_t>(block_start + iio_header_length, tx_buffer_size), start_timestamp);

  // Set the packet timestamp.
  write_iio_packet_header(span<ci16_t>(block_start, iio_header_length), start_timestamp);

  return true;
}

void radio_iio_tx_stream_v1_impl::cancel()
{
  if (tx_stream != nullptr) {
    ::iio_stream_cancel(tx_stream);
  }
}

std::unique_ptr<radio_iio_tx_stream>
ocudu::create_iio_tx_stream(const radio_iio_tx_stream::stream_description&  description,
                            const radio_iio_tx_stream::stream_dependencies& dependencies)
{
  auto stream = std::make_unique<radio_iio_tx_stream_v1_impl>(description, dependencies);
  if (stream == nullptr || !stream->is_init_successful()) {
    return nullptr;
  }
  return stream;
}
