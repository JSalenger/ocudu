// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "../helpers/iio_alignment_buffer.h"
#include "../helpers/iio_helper_functions.h"
#include "../iio_constants.h"
#include "../radio_iio_phy_device.h"
#include "radio_iio_tx_stream.h"
#include "ocudu/gateways/baseband/buffer/baseband_gateway_buffer_reader.h"
#include "ocudu/gateways/baseband/buffer/baseband_gateway_buffer_reader_view.h"
#include "ocudu/radio/radio_event_notifier.h"
#include "ocudu/support/error_handling.h"
#include <chrono>
#include <thread>

using namespace ocudu;

namespace {

/// Number of transmitted blocks between consecutive FPGA register polls.
constexpr unsigned underflow_poll_period_blocks = 1000;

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
  /// Fetches the next writable block from the stream, pushing the previously filled one, and stamps its header with
  /// \c start_timestamp. Returns false on stream error.
  bool acquire_next_block(baseband_gateway_timestamp start_timestamp);

  /// Notifies an underflow event from the transmit chain.
  void notify_underflow() const;

  /// Polls the DMA status register and notifies an underflow event if its bit is set.
  void poll_underflow();

  /// IIO channel mask.
  ::iio_channels_mask* tx_mask = nullptr;
  /// IIO Tx stream wrapping the buffer.
  ::iio_stream* tx_stream = nullptr;
  /// Cursor over the current block payload.
  iio_alignment_buffer alignment_buffer;
  /// Counts transmitted blocks to throttle the underflow poll.
  unsigned blocks_since_poll = 0;
};

} // namespace

radio_iio_tx_stream_v1_impl::radio_iio_tx_stream_v1_impl(const stream_description&  description,
                                                         const stream_dependencies& dependencies) :
  radio_iio_tx_stream(description, dependencies), alignment_buffer(1u)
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

  // Program the sampling rate on the streaming device (DAC DMA and its FIFOs).
  const long long srate = static_cast<long long>(srate_Hz);
  if (!iio_attr_write_longlong_checked(0, tx_i[0], "sampling_frequency", srate, logger)) {
    return;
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
  const ssize_t sample_size = ::iio_device_get_sample_size(tx_device, tx_mask);
  report_error_if_not(sample_size == sizeof(ci16_t),
                      "[IIO] Unexpected TX sample size of '{}' bytes (expected {}).",
                      sample_size,
                      sizeof(ci16_t));

  tx_sample_size = sizeof(ci16_t);

  // Retrieve the device buffer and wrap it with a stream of fixed-size blocks (header plus payload).
  tx_buffer = ::iio_device_get_buffer(tx_device, 0);
  if (auto err = ::iio_err(tx_buffer); err != 0) {
    logger.error("[IIO] Couldn't get the TX buffer: {}.", iio_err_to_str(err));
    tx_buffer = nullptr;
    return;
  }

  tx_stream = ::iio_buffer_create_stream(tx_buffer, iio_stream_nof_blocks, iio_header_length + tx_buffer_size, tx_mask);
  if (auto err = ::iio_err(tx_stream); err != 0) {
    logger.error("[IIO] Couldn't create the TX stream: {}.", iio_err_to_str(err));
    tx_stream = nullptr;
    return;
  }

  state.store(tx_states::SUCCESSFUL_INIT);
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
  if (auto err = ::iio_err(block); err != 0) {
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

void radio_iio_tx_stream_v1_impl::transmit(const baseband_gateway_buffer_reader&        data,
                                           const baseband_gateway_transmitter_metadata& metadata)
{
  if (state.load() == tx_states::STOP) {
    return;
  }

  if (state.load() != tx_states::STREAMING) {
    // Attempt to transition to STREAMING. Will fail if the current state is not SUCCESSFUL_INIT.
    auto expected_state = tx_states::SUCCESSFUL_INIT;
    bool success        = state.compare_exchange_weak(expected_state, tx_states::STREAMING);
    if (!success) {
      return;
    }
  }

  const unsigned nof_data_samples = data.get_nof_samples();
  unsigned       consumed         = 0;

  while (consumed != nof_data_samples) {
    // If there is no data in the alignment buffer or previous block of data is fully consumed, fetch a fresh block from
    // the streaming device.
    if (alignment_buffer.empty() || alignment_buffer.exhausted()) {
      if (!acquire_next_block(metadata.ts + consumed)) {
        return;
      }
    }

    // Get a view of the input buffer for the remaining number of samples.
    baseband_gateway_buffer_reader_view input(data, consumed, nof_data_samples - consumed);

    // Append as many input samples as fits into the alignment buffer.
    consumed += alignment_buffer.append(input, metadata.ts + consumed);
  }

  poll_underflow();
}

void radio_iio_tx_stream_v1_impl::notify_underflow() const
{
  radio_event_notifier::event_description event;
  event.source = radio_event_source::TRANSMIT;
  event.type   = radio_event_type::UNDERFLOW;
  notifier.on_radio_rt_event(event);
}

void radio_iio_tx_stream_v1_impl::poll_underflow()
{
  if (blocks_since_poll < underflow_poll_period_blocks) {
    return;
  }
  blocks_since_poll = 0;

  if (fpga_status_checker.is_tx_dma_underflow(tx_device)) {
    notify_underflow();
  }
}

unsigned radio_iio_tx_stream_v1_impl::get_buffer_size() const
{
  return tx_buffer_size;
}

void radio_iio_tx_stream_v1_impl::stop()
{
  // Mark the stream stopped so the hot path bails out, then cancel to unblock any in-flight block acquisition.
  state.store(tx_states::STOP);
  if (tx_stream != nullptr) {
    ::iio_stream_cancel(tx_stream);
  }
}

void radio_iio_tx_stream_v1_impl::wait_stop()
{
  while (state.load() != tx_states::STOP) {
    std::this_thread::sleep_for(std::chrono::microseconds(10));
  }
}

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
