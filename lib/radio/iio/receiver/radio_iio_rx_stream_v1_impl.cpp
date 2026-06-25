// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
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
#include <chrono>
#include <thread>

using namespace ocudu;

namespace {

/// Number of transmitted blocks between consecutive FPGA register polls.
constexpr unsigned overflow_poll_period_blocks = 1000;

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
  /// Fetches the next received block and loads its payload into the \c alignment_buffer. Returns false on stream error.
  bool acquire_next_block();

  /// Notifies an overflow event from the receive chain.
  void notify_overflow() const;

  /// Polls the DMA status register and notifies an overflow event if its bit is set.
  void poll_overflow();

  /// IIO channel mask.
  ::iio_channels_mask* rx_mask = nullptr;
  /// IIO Rx stream wrapping the buffer.
  ::iio_stream* rx_stream = nullptr;
  /// Cursor over the current block payload.
  iio_alignment_buffer alignment_buffer;
  /// Expected timestamp of the next block, Used as a fallback when the packet header is absent or corrupted.
  std::optional<baseband_gateway_timestamp> software_ts = 0;
  /// Counts received blocks to dealy the overflow polling.
  unsigned blocks_since_poll = 0;
};

} // namespace

radio_iio_rx_stream_v1_impl::radio_iio_rx_stream_v1_impl(const stream_description&  description,
                                                         const stream_dependencies& dependencies) :
  radio_iio_rx_stream(description, dependencies), alignment_buffer(1u)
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

  // Program the sampling rate on the streaming device (ADC DMA and its FIFOs).
  const auto srate = static_cast<long long>(srate_Hz);
  if (!iio_attr_write_longlong_checked(0, rx_i[0], "sampling_frequency", srate, logger)) {
    return;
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

  // Retrieve the device buffer and wrap it with a stream of fixed-size blocks (header plus payload).
  rx_buffer = ::iio_device_get_buffer(rx_device, 0);
  if (auto err = ::iio_err(rx_buffer); err != 0) {
    logger.error("[IIO] Couldn't get the RX buffer: {}.", iio_err_to_str(err));
    rx_buffer = nullptr;
    return;
  }

  rx_stream = ::iio_buffer_create_stream(rx_buffer, iio_stream_nof_blocks, iio_header_length + rx_buffer_size, rx_mask);
  if (auto err = ::iio_err(rx_stream); err != 0) {
    logger.error("[IIO] Couldn't create the RX stream: {}.", iio_err_to_str(err));
    rx_stream = nullptr;
    return;
  }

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

baseband_gateway_receiver::metadata radio_iio_rx_stream_v1_impl::receive(baseband_gateway_buffer_writer& data)
{
  metadata ret_md = {};

  // Do nothing if the stream has not started.
  if (state.load() != rx_states::STREAMING) {
    return ret_md;
  }

  unsigned writing_offset     = 0;
  unsigned nof_output_samples = data.get_nof_samples();

  ocudu_assert(nof_output_samples != 0, "The baseband buffer number of samples cannot be zero.");

  while (writing_offset != nof_output_samples) {
    // If there is no data in the alignment buffer, generate new data by fetch a fresh block from the streaming device.
    if (alignment_buffer.empty()) {
      if (!acquire_next_block()) {
        return ret_md;
      }
    }

    // Capture the timestamp of the first delivered sample.
    auto current_timestamp = alignment_buffer.current_ts();
    if (writing_offset == 0) {
      ret_md.ts = current_timestamp;
    }

    // Remaining samples to write to the output.
    unsigned remaining_samples = nof_output_samples - writing_offset;

    // Get a view of the output buffer for the remaining number of samples.
    baseband_gateway_buffer_writer_view data_writer(data, writing_offset, remaining_samples);

    // The output buffer view will not be filled entirely if there are not enough samples in the buffer.
    unsigned read_count = alignment_buffer.read(data_writer);

    // Increment writing offset.
    writing_offset += read_count;
  }

  poll_overflow();
  return ret_md;
}

void radio_iio_rx_stream_v1_impl::notify_overflow() const
{
  radio_event_notifier::event_description event;
  event.source = radio_event_source::RECEIVE;
  event.type   = radio_event_type::OVERFLOW;
  notifier.on_radio_rt_event(event);
}

void radio_iio_rx_stream_v1_impl::poll_overflow()
{
  if (blocks_since_poll < overflow_poll_period_blocks) {
    return;
  }
  blocks_since_poll = 0;

  if (fpga_status_checker.is_rx_dma_overflow(rx_device)) {
    notify_overflow();
  }
}

unsigned radio_iio_rx_stream_v1_impl::get_buffer_size() const
{
  return rx_buffer_size;
}

void radio_iio_rx_stream_v1_impl::start(baseband_gateway_timestamp init_time)
{
  // The stream is armed at construction; record the base timeline and begin delivering samples.
  software_ts = init_time;
  state.store(rx_states::STREAMING);
}

void radio_iio_rx_stream_v1_impl::stop()
{
  // Mark the stream stopped, then cancel to unblock any in-flight block acquisition.
  state.store(rx_states::STOP);
  if (rx_stream != nullptr) {
    ::iio_stream_cancel(rx_stream);
  }
}

void radio_iio_rx_stream_v1_impl::wait_stop()
{
  while (state.load() != rx_states::STOP) {
    std::this_thread::sleep_for(std::chrono::microseconds(10));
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
