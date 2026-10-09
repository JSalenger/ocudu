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

/// RX stream implementation for the libiio v0.x (legacy) API.
class radio_iio_rx_stream_legacy_impl : public radio_iio_rx_stream
{
public:
  /// \brief Constructs a legacy-API IIO receive stream.
  /// \param[in] description  - Stream configuration parameters.
  /// \param[in] dependencies - Stream implementation dependencies.
  radio_iio_rx_stream_legacy_impl(const stream_description& description, const stream_dependencies& dependencies);

  ~radio_iio_rx_stream_legacy_impl() override;

private:
  // See interface for documentation.
  bool acquire_next_block() override;

  // See interface for documentation.
  span<ci16_t> start_streaming() override;

  // See interface for documentation.
  void cancel() override;
};

} // namespace

radio_iio_rx_stream_legacy_impl::radio_iio_rx_stream_legacy_impl(const stream_description&  description,
                                                                 const stream_dependencies& dependencies) :
  radio_iio_rx_stream(description, dependencies)
{
  // Acquire Rx streaming device.
  rx_device = iio_device_find(&dependencies.context, description.device_name);
  if (rx_device == nullptr) {
    logger.error("[IIO] Couldn't find the RX streaming device '{}'", description.device_name);
    return;
  }
  logger.debug("[IIO] Found new '{}' RX streaming device", description.device_name);

  // Adjust the number of Rx channels of the current stream.
  rx_i.resize(nof_rx_ports, nullptr);
  rx_q.resize(nof_rx_ports, nullptr);

  // Initialize Rx streaming IIO channel(s).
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

    // Enable the RX streaming channel.
    ::iio_channel_enable(rx_i[i]);
    ::iio_channel_enable(rx_q[i]);
    logger.debug("[IIO] channel {} enabled successfully for streaming device '{}'", i, description.device_name);
  }

  // Tune the kernel buffer count (optimized for network backends). TODO: execute only for network or usb backends
  // (requires passing type of backend)?
  ::iio_device_set_kernel_buffers_count(rx_device, 32);

  // The sample size must match a single complex int16 sample (one I and one Q 16-bit component).
  // TODO: this is the current SISO limitation. For MIMO the sample size is twice of this.
  // TODO: In the MIMO case do we need to deinterleave the samples after copying from the received buffer?
  const ssize_t sample_size = ::iio_device_get_sample_size(rx_device);
  report_error_if_not(sample_size == sizeof(ci16_t),
                      "[IIO] Unexpected RX sample size of '{}' bytes (expected {}).",
                      sample_size,
                      sizeof(ci16_t));

  rx_sample_size = sizeof(ci16_t);

  state.store(rx_states::SUCCESSFUL_INIT);
}

radio_iio_rx_stream_legacy_impl::~radio_iio_rx_stream_legacy_impl()
{
  // Destroy Rx streamer (buffer).
  if (rx_buffer) {
    ::iio_buffer_destroy(rx_buffer);
    logger.debug("[IIO] Rx streamer (buffer) destroyed successfully");
  }

  // Disable the Rx streaming channels.
  for (unsigned ix = 0, ix_last = rx_i.size(); ix != ix_last; ++ix) {
    if (rx_i[ix]) {
      ::iio_channel_disable(rx_i[ix]);
    }
    if (rx_q[ix]) {
      ::iio_channel_disable(rx_q[ix]);
    }
  }
}

bool radio_iio_rx_stream_legacy_impl::acquire_next_block()
{
  // Refill Rx buffer. This call is blocking.
  const ssize_t nbytes = ::iio_buffer_refill(rx_buffer);
  if (nbytes < 0) {
    // A cancelled buffer may report an error - ignore it.
    if (state.load() == rx_states::STREAMING) {
      logger.error("[IIO] Failed to obtain the next rx block: {}.", iio_err_to_str(static_cast<int>(nbytes)));
    }
    return false;
  }
  ++blocks_since_poll;

  auto* block_start = static_cast<ci16_t*>(::iio_buffer_first(rx_buffer, rx_i[0]));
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
    logger.warning("Buffer refilled but failed to extract TS - notifying overflow");
    notify_overflow();
    software_ts = base_ts + rx_buffer_size;
  }

  // Load the block payload into the alignment buffer.
  span<ci16_t> payload(block_start + iio_header_length, rx_buffer_size);
  alignment_buffer.load_block(payload, base_ts);

  return true;
}

span<ci16_t> radio_iio_rx_stream_legacy_impl::start_streaming()
{
  // Creating the buffer starts the DMA, thus we do it when the stream start is requested.

  // TODO: check if 'NOF_BUFFER_BLOCKS' needs to be made configurable.
  // Create an IIO buffer for the Rx stream.
  constexpr unsigned NOF_BUFFER_BLOCKS = 1;
  size_t             nof_samples       = static_cast<size_t>(iio_header_length + NOF_BUFFER_BLOCKS * rx_buffer_size);
  rx_buffer                            = ::iio_device_create_buffer(rx_device, nof_samples, false);
  if (rx_buffer == nullptr) {
    logger.error("[IIO] Unable to create a Rx streamer for device,  [buffer size={}, cyclic={}]", nof_samples, false);
    return {};
  }
  logger.debug("[IIO] Created Rx streamer for device, [buffer size={}, cyclic={}]", nof_samples, false);

  // Refill Rx buffer. This call is blocking.
  const ssize_t nbytes = ::iio_buffer_refill(rx_buffer);
  if (nbytes < 0) {
    logger.error("[IIO] Failed to obtain the first rx block: {}.", iio_err_to_str(static_cast<int>(nbytes)));
    return {};
  }

  auto* block_start = static_cast<ci16_t*>(::iio_buffer_first(rx_buffer, rx_i[0]));
  return {block_start, iio_header_length + rx_buffer_size};
}

void radio_iio_rx_stream_legacy_impl::cancel()
{
  if (rx_buffer != nullptr) {
    ::iio_buffer_cancel(rx_buffer);
  }
}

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
