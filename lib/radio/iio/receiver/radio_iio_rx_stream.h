// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "../helpers/iio_helper_functions.h"
#include "ocudu/gateways/baseband/baseband_gateway_receiver.h"
#include "ocudu/ocudulog/ocudulog.h"
#include <atomic>
#include <iio.h>
#include <memory>
#include <vector>

namespace ocudu {

class radio_event_notifier;
class radio_iio_fpga_status_checker;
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
    /// Baseband sampling rate in Hz.
    double srate_Hz;
    /// Number of Rx RF ports.
    size_t nof_rx_ports;
    /// Size of the Rx buffer (in samples).
    unsigned rx_buffer_size;
  };

  /// Describes the dependencies of an IIO receive stream.
  struct stream_dependencies {
    /// IIO context that owns the streaming device.
    ::iio_context& context;
    /// FPGA status checker obtained from a PHY device.
    const radio_iio_fpga_status_checker& fpga_status_checker;
    /// Radio notification interface.
    radio_event_notifier& notifier;
    /// Logger.
    ocudulog::basic_logger& logger;
  };

  radio_iio_rx_stream(const stream_description& description, const stream_dependencies& dependencies) :
    context(dependencies.context),
    fpga_status_checker(dependencies.fpga_status_checker),
    notifier(dependencies.notifier),
    logger(dependencies.logger),
    srate_Hz(description.srate_Hz),
    nof_rx_ports(description.nof_rx_ports),
    rx_buffer_size(description.rx_buffer_size)
  {
  }

  ~radio_iio_rx_stream() override = default;

  /// Gets the optimal receiver buffer size in samples.
  virtual unsigned get_buffer_size() const = 0;

  /// \brief Starts the receive stream at the time indicated by \c init_time.
  ///
  /// \param[in] init_time IIO system timestamp value at which the receive stream should start.
  virtual void start(baseband_gateway_timestamp init_time) = 0;

  /// Stops the reception.
  virtual void stop() = 0;

  /// Waits until the receive stream has stopped.
  virtual void wait_stop() = 0;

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
  /// Locates and returns a pointer to a streaming channel with the given index. Returns \c nullptr on failure.
  ::iio_channel* find_stream_channel(unsigned channel_index) const
  {
    // Try first the voltage<N> channel.
    auto rx_channel = find_voltage_channel(rx_device, channel_index, false);
    if (rx_channel.has_value()) {
      return *rx_channel;
    }
    logger.warning("{}", rx_channel.error());

    // On failure fall back to an altvoltage<N> channel.
    rx_channel = find_altvoltage_channel(rx_device, channel_index, false);
    if (!rx_channel.has_value()) {
      logger.warning("{}", rx_channel.error());
      return nullptr;
    }
    return *rx_channel;
  }

  /// Offset between channels belonging to different ports.
  static constexpr unsigned port_channels_offset = 2u;

  /// Receive stream states.
  enum class rx_states : unsigned { UNINITIALIZED = 0, SUCCESSFUL_INIT, STREAMING, STOP };

  /// IIO context.
  ::iio_context& context;
  /// FPGA status checker obtained from the PHY device.
  const radio_iio_fpga_status_checker& fpga_status_checker;
  /// Radio notification interface.
  radio_event_notifier& notifier;
  /// RF logger.
  ocudulog::basic_logger& logger;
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

  /// Rx sample size in bytes.
  size_t rx_sample_size = 0;
  /// Baseband sampling rate in Hz.
  double srate_Hz;
  /// Port identifier.
  std::string rf_port_id;
  /// Number of Rx RF ports.
  size_t nof_rx_ports;
  /// Size of the Rx buffer (in samples).
  unsigned rx_buffer_size;
};

/// \brief Builds a concrete IIO receive stream selected at compile time by the legacy/v1 build split.
///
/// \param[in] description  - Stream configuration parameters.
/// \param[in] dependencies - Stream implementation dependencies.
/// \return A valid stream on success, \c nullptr when initialisation failed.
std::unique_ptr<radio_iio_rx_stream> create_iio_rx_stream(const radio_iio_rx_stream::stream_description&  description,
                                                          const radio_iio_rx_stream::stream_dependencies& dependencies);

} // namespace ocudu
