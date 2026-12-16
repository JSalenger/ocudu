// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "../helpers/iio_alignment_buffer.h"
#include "../iio_constants.h"
#include "../radio_iio_phy_device.h"
#include "iio_tx_metrics_collector.h"
#include "ocudu/gateways/baseband/baseband_gateway_transmitter.h"
#include "ocudu/ocudulog/ocudulog.h"
#include "ocudu/support/synchronization/stop_event.h"
#include <iio.h>

namespace ocudu {

class iio_timeline;
class radio_event_notifier;

/// \brief Abstract base for an IIO-backed gateway transmitter.
///
/// Two implementations exist, one for the libiio v0.x (legacy) API and one for the v1.x API.
/// The build system selects one of them depending on the detected libiio version.
class radio_iio_tx_stream : public baseband_gateway_transmitter
{
public:
  /// Parameters to create an IIO transmit stream.
  struct stream_description {
    /// Streaming device name.
    const char* device_name = nullptr;
    /// Number of Tx RF ports.
    size_t nof_tx_ports = 0;
    /// Size of the Tx buffer (in samples).
    unsigned tx_buffer_size = 0;
    /// Streaming metrics flag (\c true to report the streaming metrics periodically).
    bool enable_metrics = false;
    /// DMA block alignment flag (\c true to align the DMA blocks with the transmit buffers and push them when full).
    bool enable_block_alignment = true;
  };

  /// Dependencies of an IIO transmit stream.
  struct stream_dependencies {
    /// IIO context that owns the streaming device.
    ::iio_context& context;
    /// FPGA status reader obtained from a PHY device.
    const radio_iio_fpga_status_reader& fpga_status_reader;
    /// Radio notification interface.
    radio_event_notifier& notifier;
    /// Logger.
    ocudulog::basic_logger& logger;
    /// Baseband timeline shared with the receive stream.
    const iio_timeline& timeline;
  };

  radio_iio_tx_stream(const stream_description& description, const stream_dependencies& dependencies) :
    context(dependencies.context),
    fpga_status_reader(dependencies.fpga_status_reader),
    notifier(dependencies.notifier),
    logger(dependencies.logger),
    timeline(dependencies.timeline),
    nof_tx_ports(description.nof_tx_ports),
    tx_buffer_size(description.tx_buffer_size),
    block_alignment_enabled(description.enable_block_alignment),
    metrics_collector(iio_tx_metrics_collector::collector_description{.enabled    = description.enable_metrics,
                                                                      .block_size = description.tx_buffer_size},
                      iio_tx_metrics_collector::collector_dependencies{.time_reader = dependencies.fpga_status_reader,
                                                                       .logger      = dependencies.logger}),
    alignment_buffer(iio_nof_stream_channels_supported)
  {
  }

  ~radio_iio_tx_stream() override = default;

  radio_iio_tx_stream(const radio_iio_tx_stream&)            = delete;
  radio_iio_tx_stream& operator=(const radio_iio_tx_stream&) = delete;
  radio_iio_tx_stream(radio_iio_tx_stream&&)                 = delete;
  radio_iio_tx_stream& operator=(radio_iio_tx_stream&&)      = delete;

  // See interface for documentation.
  void transmit(const baseband_gateway_buffer_reader&        data,
                const baseband_gateway_transmitter_metadata& metadata) override;

  /// Gets the optimal transmitter buffer size in samples.
  [[nodiscard]] unsigned get_buffer_size() const { return tx_buffer_size; }

  /// \brief Stops the transmission.
  ///
  /// Cancels any in-flight libiio call and waits for the \c transmit method to finish its work.
  void stop();

  /// Returns true when the stream initialized successfully.
  [[nodiscard]] bool is_init_successful() const { return state.load() == tx_states::successful_init; }

protected:
  /// \brief Cancels streaming.
  ///
  /// Unblocks any libiio call so that a pending \c acquire_next_block returns.
  virtual void cancel() = 0;

  /// Locates and returns a pointer to a streaming channel with the given index. Returns \c nullptr on failure.
  [[nodiscard]] ::iio_channel* find_stream_channel(unsigned channel_index) const;

  /// Notifies an 'underflow' event from the transmit chain.
  void notify_underflow() const;

  /// Notifies a 'late' event in the transmit chain.
  void notify_late() const;

  /// Polls the DMA status register and notifies an 'underflow' event if its bit is set.
  void poll_underflow();

  /// Offset between channels belonging to different ports.
  static constexpr unsigned port_channels_offset = 2u;

  /// Transmit stream states.
  enum class tx_states : unsigned { uninitialized = 0, successful_init, streaming, stop };

private:
  /// Fetches the next writable block from the stream, pushing the previously filled one, and stamps its header with
  /// \c start_timestamp. Returns false on stream error.
  [[nodiscard]] virtual bool acquire_next_block(baseband_gateway_timestamp start_timestamp) = 0;

  /// \brief Fetches the next writable block, pushing the previously filled one, and records the push margin and the
  /// acquisition time. Returns false on stream error.
  [[nodiscard]] bool try_fetching_next_block(baseband_gateway_timestamp start_timestamp);

  /// Moves the stream to the streaming state if it is initialized. Returns true if the stream is streaming.
  [[nodiscard]] bool try_start_streaming();

  /// \brief Computes the FPGA timestamp of the first sample of the next DMA block.
  /// \param[in] first_sample_ts     FPGA timestamp of the first input sample not yet written to a DMA block.
  /// \param[in] nof_pending_samples Number of input samples not yet written to a DMA block.
  /// \return The block start timestamp, aligned with the transmit buffers when the block alignment is enabled.
  [[nodiscard]] baseband_gateway_timestamp compute_next_block_start(baseband_gateway_timestamp first_sample_ts,
                                                                    unsigned nof_pending_samples) const;

protected:
  /// IIO context.
  ::iio_context& context;
  /// FPGA status reader obtained from a PHY device.
  const radio_iio_fpga_status_reader& fpga_status_reader;
  /// Radio notification interface.
  radio_event_notifier& notifier;
  /// RF logger.
  ocudulog::basic_logger& logger;
  /// Baseband timeline shared with the receive stream.
  const iio_timeline& timeline;
  /// IIO Tx streaming device, owned by the IIO context.
  ::iio_device* tx_device = nullptr;
  /// IIO (I) Tx channels.
  std::vector<::iio_channel*> tx_i;
  /// IIO (Q) Tx channels.
  std::vector<::iio_channel*> tx_q;
  /// IIO Tx buffer.
  ::iio_buffer* tx_buffer = nullptr;
  /// Transmission state.
  std::atomic<tx_states> state{tx_states::uninitialized};
  /// Stop manager.
  rt_stop_event_source stop_control;
  /// Tx sample size in bytes.
  size_t tx_sample_size = 0;
  /// Number of Tx RF ports.
  size_t nof_tx_ports = 0;
  /// Size of the Tx buffer (in samples).
  unsigned tx_buffer_size = 0;
  /// DMA block alignment flag (\c true to align the DMA blocks with the transmit buffers and push them when full).
  bool block_alignment_enabled = false;
  /// Streaming metrics collector.
  iio_tx_metrics_collector metrics_collector;
  /// View over the current block payload.
  iio_alignment_buffer alignment_buffer;
  /// Number of blocks transmitted since the last underflow poll.
  unsigned blocks_since_poll = 0;
};

/// \brief Builds a concrete IIO transmit stream selected at compile time by the legacy/v1 build split.
///
/// \param[in] description  Stream configuration parameters.
/// \param[in] dependencies Stream implementation dependencies.
/// \return A valid stream on success, \c nullptr when initialization failed.
[[nodiscard]] std::unique_ptr<radio_iio_tx_stream>
create_iio_tx_stream(const radio_iio_tx_stream::stream_description&  description,
                     const radio_iio_tx_stream::stream_dependencies& dependencies);

} // namespace ocudu
