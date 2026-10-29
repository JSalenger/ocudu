// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "../helpers/iio_alignment_buffer.h"
#include "../helpers/iio_timeline.h"
#include "../radio_iio_phy_device.h"
#include "iio_tx_metrics_collector.h"
#include "ocudu/gateways/baseband/baseband_gateway_transmitter.h"
#include "ocudu/ocudulog/ocudulog.h"
#include "ocudu/support/synchronization/stop_event.h"
#include <iio.h>

namespace ocudu {

class radio_event_notifier;
class radio_iio_phy_device;

/// \brief Abstract base for an IIO-backed gateway transmitter.
///
/// Two implementations exist - one for the libiio v0.x (legacy) API and one for the v1.x API.
/// The build system selects one of them depending on the detected libiio version.
class radio_iio_tx_stream : public baseband_gateway_transmitter
{
public:
  /// Describes the necessary parameters to create an IIO transmit stream.
  struct stream_description {
    /// Streaming device name.
    const char* device_name;
    /// Number of Tx RF ports.
    size_t nof_tx_ports;
    /// Size of the Tx buffer (in samples).
    unsigned tx_buffer_size;
    /// Enables periodic streaming metrics reports.
    bool enable_metrics = false;
    /// Aligns the DMA blocks with the transmit buffers and pushes them as soon as they are full.
    bool enable_block_alignment = true;
  };

  /// Describes the dependencies of an IIO transmit stream.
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
    metrics_collector(description.enable_metrics,
                      description.tx_buffer_size,
                      dependencies.fpga_status_reader,
                      dependencies.logger),
    alignment_buffer(1u)
  {
  }

  virtual ~radio_iio_tx_stream() = default;

  // See \ref baseband_gateway_transmitter interface for documentation.
  void transmit(const baseband_gateway_buffer_reader&        data,
                const baseband_gateway_transmitter_metadata& metadata) override;

  /// Gets the optimal transmitter buffer size in samples.
  unsigned get_buffer_size() { return tx_buffer_size; }

  /// \brief Stops the transmission.
  ///
  /// Cancels any in-flight libiio call and waits for the \c transmit method to finish its work.
  void stop();

  /// Returns true when the stream initialised successfully.
  bool init_successful() const { return state.load() == tx_states::SUCCESSFUL_INIT; }

protected:
  /// \brief Cancels streaming.
  ///
  /// This method is called by the \c stop(). It unblocks any libiio call so that a pending \c acquire_next_block
  /// returns.
  virtual void cancel() = 0;

  /// Locates and returns a pointer to a streaming channel with the given index. Returns \c nullptr on failure.
  ::iio_channel* find_stream_channel(unsigned channel_index) const;

  /// Notifies an 'underflow' event from the transmit chain.
  void notify_underflow() const;

  /// Notifies a 'late' event in the transmit chain.
  void notify_late() const;

  /// Polls the DMA status register and notifies an 'underflow' event if its bit is set.
  void poll_underflow();

  /// Offset between channels belonging to different ports.
  static constexpr unsigned port_channels_offset = 2u;

  /// Transmit stream states.
  enum class tx_states : unsigned { UNINITIALIZED = 0, SUCCESSFUL_INIT, STREAMING, STOP };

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
  /// Pointer to an IIO Tx streaming device, owned by the IIO context.
  ::iio_device* tx_device = nullptr;
  /// Vector of pointers to IIO (I) Tx channels.
  std::vector<::iio_channel*> tx_i;
  /// Vector of pointers to IIO (Q) Tx channels.
  std::vector<::iio_channel*> tx_q;
  /// IIO buffer.
  ::iio_buffer* tx_buffer = nullptr;

  /// Transmission state.
  std::atomic<tx_states> state{tx_states::UNINITIALIZED};
  /// Stop manager.
  rt_stop_event_source stop_control;

  /// Tx sample size in bytes.
  size_t tx_sample_size;
  /// Number of Tx RF ports.
  size_t nof_tx_ports;
  /// Size of the Tx buffer (in samples).
  unsigned tx_buffer_size;
  /// Set to true to align the DMA blocks with the transmit buffers and push them as soon as they are full.
  bool block_alignment_enabled;
  /// Streaming metrics collector.
  iio_tx_metrics_collector metrics_collector;
  /// A view over the current block payload.
  iio_alignment_buffer alignment_buffer;
  /// Counts transmitted blocks to throttle the underflow poll.
  unsigned blocks_since_poll = 0;

private:
  /// Fetches the next writable block from the stream, pushing the previously filled one, and stamps its header with
  /// \c start_timestamp. Returns false on stream error.
  virtual bool acquire_next_block(baseband_gateway_timestamp start_timestamp) = 0;

  /// \brief Fetches the next writable block, pushing the previously filled one, and records the push margin and the
  /// acquisition time. Returns false on stream error.
  bool try_fetching_next_block(baseband_gateway_timestamp start_timestamp);
};

/// \brief Builds a concrete IIO transmit stream selected at compile time by the legacy/v1 build split.
///
/// \param[in] description  - Stream configuration parameters.
/// \param[in] dependencies - Stream implementation dependencies.
/// \return A valid stream on success, \c nullptr when initialisation failed.
std::unique_ptr<radio_iio_tx_stream> create_iio_tx_stream(const radio_iio_tx_stream::stream_description&  description,
                                                          const radio_iio_tx_stream::stream_dependencies& dependencies);

} // namespace ocudu
