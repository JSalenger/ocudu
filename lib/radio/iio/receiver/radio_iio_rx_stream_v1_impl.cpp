// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "../helpers/iio_alignment_buffer.h"
#include "../helpers/iio_helper_functions.h"
#include "../iio_constants.h"
#include "../radio_iio_phy_device.h"
#include "radio_iio_rx_stream.h"
#include "ocudu/gateways/baseband/buffer/baseband_gateway_buffer_writer.h"
#include "ocudu/gateways/baseband/buffer/baseband_gateway_buffer_writer_view.h"
#include "ocudu/radio/radio_event_notifier.h"
#include "ocudu/support/error_handling.h"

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

private:
  // See interface for documentation.
  bool acquire_next_block() override;

  // See interface for documentation.
  span<ci16_t> start_streaming() override;

  // See interface for documentation.
  void cancel() override;

  /// IIO channel mask.
  ::iio_channels_mask* rx_mask = nullptr;
  /// IIO Rx stream wrapping the buffer.
  ::iio_stream* rx_stream = nullptr;
};

} // namespace

radio_iio_rx_stream_v1_impl::radio_iio_rx_stream_v1_impl(const stream_description&  description,
                                                         const stream_dependencies& dependencies) :
  radio_iio_rx_stream(description, dependencies)
{
  // Locate the RX streaming device.
  rx_device = ::iio_context_find_device(&context, description.device_name);
  if (rx_device == nullptr) {
    logger.error("[IIO] Couldn't find the RX streaming device '{}'", description.device_name);
    return;
  }

  logger.debug("[IIO] Found new '{}' RX streaming device", description.device_name);

  // Locate the I/Q channels.
  rx_i.resize(nof_rx_ports, nullptr);
  rx_q.resize(nof_rx_ports, nullptr);
  for (unsigned i = 0, e = nof_rx_ports; i != e; ++i) {
    rx_i[i] = find_stream_channel(i * port_channels_offset);
    if (rx_i[i] == nullptr) {
      logger.error("[IIO] Couldn't get I-channel for RX streaming device '{}' and port {}", description.device_name, i);
      return;
    }

    rx_q[i] = find_stream_channel(i * port_channels_offset + 1u);
    if (rx_q[i] == nullptr) {
      logger.error("[IIO] Couldn't get Q-channel for RX streaming device '{}' and port {}", description.device_name, i);
      return;
    }
  }

  // Create the channels mask and enable both I and Q channels into it.
  rx_mask = ::iio_create_channels_mask(::iio_device_get_channels_count(rx_device));
  if (rx_mask == nullptr) {
    logger.error("[IIO] Couldn't create the RX channels mask.");
    return;
  }
  for (unsigned i = 0, e = nof_rx_ports; i != e; ++i) {
    ::iio_channel_enable(rx_i[i], rx_mask);
    ::iio_channel_enable(rx_q[i], rx_mask);
  }

  // The sample size must match a single complex int16 sample (one I and one Q 16-bit component).
  // TODO: this is the current SISO limitation. For MIMO the sample size is twice of this.
  // TODO: In the MIMO case do we need to deinterleave the samples after copying from the received buffer?
  const ssize_t sample_size = ::iio_device_get_sample_size(rx_device, rx_mask);
  report_error_if_not(sample_size == sizeof(ci16_t),
                      "[IIO] Unexpected RX sample size of '{}' bytes (expected {}).",
                      sample_size,
                      sizeof(ci16_t));

  rx_sample_size = sizeof(ci16_t);

  state.store(rx_states::SUCCESSFUL_INIT);
}

radio_iio_rx_stream_v1_impl::~radio_iio_rx_stream_v1_impl()
{
  // Destroy in reverse order of construction: stream, then channels mask.
  // Note: there is no destroy function for the buffer, it is owned by the IIO device.
  if (rx_stream != nullptr) {
    ::iio_stream_destroy(rx_stream);
  }
  if (rx_mask != nullptr) {
    ::iio_channels_mask_destroy(rx_mask);
  }
}

bool radio_iio_rx_stream_v1_impl::acquire_next_block()
{
  if (rx_stream == nullptr) {
    return false;
  }

  const ::iio_block* block = ::iio_stream_get_next_block(rx_stream);
  if (auto err = ::iio_err(block); err != 0) {
    // A cancelled stream may report an error - ignore it.
    if (state.load() == rx_states::STREAMING) {
      logger.error("[IIO] Failed to obtain the next RX block: {}.", iio_err_to_str(err));
    }
    return false;
  }
  ++blocks_since_poll;

  auto* block_start = static_cast<ci16_t*>(::iio_block_first(block, rx_i[0]));
  auto  received_ts = parse_iio_packet_header(span<const ci16_t>(block_start, iio_header_length));

  baseband_gateway_timestamp base_ts = software_ts.value_or(0);
  // A failed parsing (corrupted sync words, or hardware without the timestamping HDL) notifies an overflow and falls
  // back to the next expected timestamp.
  if (received_ts.has_value()) {
    base_ts = *received_ts;
    // Check whether a received timestamp jumps away from the expected contiguous value.
    // In this case, notify an overflow and resync the time.
    auto status = check_rx_block_continuity(base_ts, software_ts, rx_buffer_size);
    if (status.overflow) {
      notify_overflow();
      logger.debug("Overflow, [received_ts={}, expected_ts={}, rx_buffer_size={}]",
                   base_ts,
                   software_ts.value(),
                   rx_buffer_size);
    }
    software_ts = status.next_expected;
  } else {
    notify_overflow();
    software_ts = base_ts + rx_buffer_size;
  }

  // Load the block payload into the alignment buffer.
  span<ci16_t> payload(block_start + iio_header_length, rx_buffer_size);
  alignment_buffer.load_block(payload, base_ts);
  return true;
}

span<ci16_t> radio_iio_rx_stream_v1_impl::start_streaming()
{
  // Creating the stream and buffer starts the DMA, thus we do it when the stream start is requested.

  // Retrieve the device-owned buffer and wrap it with a stream of fixed-size blocks (header plus payload).
  rx_buffer = ::iio_device_get_buffer(rx_device, 0);
  if (auto err = ::iio_err(rx_buffer); err != 0) {
    logger.error("[IIO] Couldn't get the RX buffer: {}.", iio_err_to_str(err));
    rx_buffer = nullptr;
    return {};
  }

  rx_stream = ::iio_buffer_create_stream(rx_buffer, iio_stream_nof_blocks, iio_header_length + rx_buffer_size, rx_mask);
  if (auto err = ::iio_err(rx_stream); err != 0) {
    logger.error("[IIO] Couldn't create the RX stream: {}.", iio_err_to_str(err));
    rx_stream = nullptr;
    return {};
  }

  logger.debug("[IIO] Created Rx stream, [nof blocks={}, block size={}]",
               iio_stream_nof_blocks,
               iio_header_length + rx_buffer_size);

  const ::iio_block* block = ::iio_stream_get_next_block(rx_stream);
  if (auto err = ::iio_err(block); err != 0) {
    logger.error("[IIO] Failed to obtain the first RX block: {}.", iio_err_to_str(err));
    return {};
  }

  auto* block_start = static_cast<ci16_t*>(::iio_block_first(block, rx_i[0]));
  return {block_start, iio_header_length + rx_buffer_size};
}

void radio_iio_rx_stream_v1_impl::cancel()
{
  if (rx_stream != nullptr) {
    ::iio_stream_cancel(rx_stream);
  }
}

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
