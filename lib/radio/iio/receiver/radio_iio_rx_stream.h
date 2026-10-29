// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "../helpers/iio_alignment_buffer.h"
#include "../helpers/iio_rx_block_parser.h"
#include "../helpers/iio_timeline.h"
#include "../radio_iio_phy_device.h"
#include "iio_rx_metrics_collector.h"
#include "ocudu/gateways/baseband/baseband_gateway_receiver.h"
#include "ocudu/ocudulog/ocudulog.h"
#include "ocudu/support/synchronization/stop_event.h"
#include <atomic>
#include <iio.h>
#include <memory>
#include <vector>

namespace ocudu {

class radio_event_notifier;
class radio_iio_phy_device;

/// \brief Abstract base for an IIO-backed gateway receiver.
///
/// Two implementations exist - one for the libiio v0.x (legacy) API and one for the v1.x API.
/// The build system selects one of them depending on the detected libiio version.
class radio_iio_rx_stream : public baseband_gateway_receiver
{
public:
  /// Describes the necessary parameters to create an IIO receive stream.
  struct stream_description {
    /// Streaming device name.
    const char* device_name;
    /// Number of Rx RF ports.
    size_t nof_rx_ports;
    /// Size of the Rx buffer (in samples).
    unsigned rx_buffer_size;
    /// Enables periodic streaming metrics reports.
    bool enable_metrics = false;
    /// Aligns the receive DMA blocks with the lower PHY slot grid by shifting the baseband timeline at start.
    bool enable_block_alignment = true;
  };

  /// Describes the dependencies of an IIO receive stream.
  struct stream_dependencies {
    /// IIO context that owns the streaming device.
    ::iio_context& context;
    /// FPGA status reader obtained from a PHY device.
    const radio_iio_fpga_status_reader& fpga_status_reader;
    /// Radio notification interface.
    radio_event_notifier& notifier;
    /// Logger.
    ocudulog::basic_logger& logger;
    /// Baseband timeline shared with the transmit stream.
    iio_timeline& timeline;
  };

  radio_iio_rx_stream(const stream_description& description, const stream_dependencies& dependencies) :
    context(dependencies.context),
    fpga_status_reader(dependencies.fpga_status_reader),
    notifier(dependencies.notifier),
    logger(dependencies.logger),
    timeline(dependencies.timeline),
    nof_rx_ports(description.nof_rx_ports),
    rx_buffer_size(description.rx_buffer_size),
    block_alignment_enabled(description.enable_block_alignment),
    metrics_collector(description.enable_metrics, dependencies.fpga_status_reader, dependencies.logger),
    alignment_buffer(1u),
    block_parser(description.rx_buffer_size)
  {
  }

  virtual ~radio_iio_rx_stream() = default;

  // See radio_iio_rx_stream / baseband_gateway_receiver for documentation.
  metadata receive(baseband_gateway_buffer_writer& data) override;

  /// Gets the optimal receiver buffer size in samples.
  unsigned get_buffer_size() { return rx_buffer_size; }

  /// \brief Starts the receive stream and sets the initial FPGA-based timestamp.
  ///
  /// \param[in] init_time IIO system timestamp value at which the receive stream should start.
  void start(baseband_gateway_timestamp init_time);

  /// \brief Stops the reception.
  ///
  /// Cancels any in-flight libiio call and waits for the \c receive method to finish its work.
  void stop();

  /// Returns true when the stream initialised successfully.
  bool init_successful() const { return state.load() == rx_states::SUCCESSFUL_INIT; }

  /// This struct is used to indicate a reception timestamp discontinuity.
  struct rx_block_status {
    /// True when an overflow should be notified for this block.
    bool overflow = false;
    /// Expected timestamp of the next received block.
    baseband_gateway_timestamp next_expected = 0;
  };

  /// \brief Checks RX block timestamp continuity. A parsed packet header timestamp that jumps away from the expected
  /// value indicates dropped blocks.
  /// \param[in] received_ts Timestamp parsed from the block header.
  /// \param[in] expected_ts Expected timestamp of the received block.
  /// \param[in] nof_samples Number of payload samples received in a block, used to compute the next expected timestamp.
  ///
  /// \return The overflow flag and the next expected timestamp.
  static rx_block_status check_rx_block_continuity(baseband_gateway_timestamp                received_ts,
                                                   std::optional<baseband_gateway_timestamp> expected_ts,
                                                   unsigned                                  nof_samples)
  {
    rx_block_status dec;
    dec.overflow      = expected_ts.has_value() && (received_ts != *expected_ts);
    dec.next_expected = received_ts + nof_samples;
    return dec;
  }

protected:
  /// \brief Starts the DMA and waits for the first received block.
  ///
  /// \return The first DMA block, i.e., \ref iio_header_length plus \c rx_buffer_size samples, or an empty span if the
  /// stream could not be started.
  virtual span<ci16_t> start_streaming() = 0;

  /// \brief Cancels streaming.
  ///
  /// This method is called by the \c stop(). It unblocks any libiio call so that a pending \c acquire_next_block
  /// returns.
  virtual void cancel() = 0;

  /// Locates and returns a pointer to a streaming channel with the given index. Returns \c nullptr on failure.
  ::iio_channel* find_stream_channel(unsigned channel_index) const;

  /// Notifies an overflow event from the receive chain.
  void notify_overflow();

  /// Polls the DMA status register and notifies an overflow event if its bit is set.
  void poll_overflow();

  /// \brief Parses a DMA block, checks its timestamp continuity and loads its samples into the alignment buffer.
  ///
  /// \param[in] block DMA block, i.e., \ref iio_header_length plus \c rx_buffer_size samples.
  void load_received_block(span<ci16_t> block);

  /// Offset between channels belonging to different ports.
  static constexpr unsigned port_channels_offset = 2u;

  /// Receive stream states.
  enum class rx_states : unsigned { UNINITIALIZED = 0, SUCCESSFUL_INIT, STREAMING, STOP };

  /// IIO context.
  ::iio_context& context;
  /// FPGA status reader obtained from the PHY device.
  const radio_iio_fpga_status_reader& fpga_status_reader;
  /// Radio notification interface.
  radio_event_notifier& notifier;
  /// RF logger.
  ocudulog::basic_logger& logger;
  /// Baseband timeline shared with the transmit stream.
  iio_timeline& timeline;
  /// Pointer to an IIO Rx streaming device, owned by the IIO context.
  ::iio_device* rx_device = nullptr;
  /// Vector of pointers to IIO (I) Rx channels.
  std::vector<::iio_channel*> rx_i;
  /// Vector of pointers to IIO (Q) Rx channels.
  std::vector<::iio_channel*> rx_q;
  /// IIO buffer.
  ::iio_buffer* rx_buffer = nullptr;

  /// Reception state.
  std::atomic<rx_states> state{rx_states::UNINITIALIZED};
  /// Stop manager.
  rt_stop_event_source stop_control;

  /// Rx sample size in bytes.
  size_t rx_sample_size = 0;
  /// Port identifier.
  std::string rf_port_id;
  /// Number of Rx RF ports.
  size_t nof_rx_ports;
  /// Size of the Rx buffer (in samples).
  unsigned rx_buffer_size;
  /// Set to true to align the receive DMA blocks with the lower PHY slot grid when the stream starts.
  bool block_alignment_enabled;
  /// Streaming metrics collector.
  iio_rx_metrics_collector metrics_collector;
  /// A view over the current block payload.
  iio_alignment_buffer alignment_buffer;
  /// Locates the packet header within the received blocks.
  iio_rx_block_parser block_parser;
  /// Expected timestamp of the next block, Used as a fallback when the packet header is absent or corrupted.
  std::optional<baseband_gateway_timestamp> software_ts = 0;
  /// True if the packet header of the last received block was found.
  bool last_block_had_header = true;
  /// Slot grid alignment flag, true while the received blocks start on the slot grid after aligning them at start.
  bool blocks_on_slot_grid = false;
  /// Counts received blocks to dealy the overflow polling.
  unsigned blocks_since_poll = 0;

private:
  /// Fetches the next received block and loads its payload into the \c alignment_buffer. Returns false on stream error.
  virtual bool acquire_next_block() = 0;

  /// Fetches the next received block and records its acquisition time. Returns false on stream error.
  bool try_fetching_next_block();
};

/// \brief Builds a concrete IIO receive stream selected at compile time by the legacy/v1 build split.
///
/// \param[in] description  - Stream configuration parameters.
/// \param[in] dependencies - Stream implementation dependencies.
/// \return A valid stream on success, \c nullptr when initialisation failed.
std::unique_ptr<radio_iio_rx_stream> create_iio_rx_stream(const radio_iio_rx_stream::stream_description&  description,
                                                          const radio_iio_rx_stream::stream_dependencies& dependencies);

} // namespace ocudu
