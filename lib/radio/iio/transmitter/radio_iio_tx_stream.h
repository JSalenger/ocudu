// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "../helpers/iio_helper_functions.h"
#include "ocudu/gateways/baseband/baseband_gateway_transmitter.h"
#include "ocudu/ocudulog/ocudulog.h"
#include <atomic>
#include <iio.h>
#include <memory>

namespace ocudu {

class radio_event_notifier;
class radio_iio_fpga_status_checker;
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
    /// Baseband sampling rate in Hz.
    double srate_Hz;
    /// Number of Tx RF ports.
    size_t nof_tx_ports;
    /// Size of the Tx buffer (in samples).
    unsigned tx_buffer_size;
  };

  /// Describes the dependencies of an IIO transmit stream.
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

  radio_iio_tx_stream(const stream_description& description, const stream_dependencies& dependencies) :
    context(dependencies.context),
    fpga_status_checker(dependencies.fpga_status_checker),
    notifier(dependencies.notifier),
    logger(dependencies.logger),
    srate_Hz(description.srate_Hz),
    nof_tx_ports(description.nof_tx_ports),
    tx_buffer_size(description.tx_buffer_size)
  {
  }

  virtual ~radio_iio_tx_stream() = default;

  /// Gets the optimal transmitter buffer size in samples.
  virtual unsigned get_buffer_size() const = 0;

  /// Stops the transmission.
  virtual void stop() = 0;

  /// Waits until the transmit stream has stopped.
  virtual void wait_stop() = 0;

  /// Returns true when the stream initialised successfully.
  bool init_successful() const { return state.load() == tx_states::SUCCESSFUL_INIT; }

protected:
  /// Locates and returns a pointer to a streaming channel with the given index. Returns \c nullptr on failure.
  ::iio_channel* find_stream_channel(unsigned channel_index) const
  {
    // Try first the voltage<N> channel.
    auto tx_channel = find_voltage_channel(tx_device, channel_index, true);
    if (tx_channel.has_value()) {
      return *tx_channel;
    }
    logger.warning("{}", tx_channel.error());

    // On failure fall back to an altvoltage<N> channel.
    tx_channel = find_altvoltage_channel(tx_device, channel_index);
    if (!tx_channel.has_value()) {
      logger.warning("{}", tx_channel.error());
      return nullptr;
    }
    return *tx_channel;
  }

  /// Offset between channels belonging to different ports.
  static constexpr unsigned port_channels_offset = 2u;

  /// Transmit stream states.
  enum class tx_states : unsigned { UNINITIALIZED = 0, SUCCESSFUL_INIT, STREAMING, STOP };

  /// IIO context.
  ::iio_context& context;
  /// FPGA status checker obtained from a PHY device.
  const radio_iio_fpga_status_checker& fpga_status_checker;
  /// Radio notification interface.
  radio_event_notifier& notifier;
  /// RF logger.
  ocudulog::basic_logger& logger;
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

  /// Tx sample size in bytes.
  size_t tx_sample_size;
  /// Baseband sampling rate in Hz.
  double srate_Hz;
  /// Number of Tx RF ports.
  size_t nof_tx_ports;
  /// Size of the Tx buffer (in samples).
  unsigned tx_buffer_size;
};

/// \brief Builds a concrete IIO transmit stream selected at compile time by the legacy/v1 build split.
///
/// \param[in] description  - Stream configuration parameters.
/// \param[in] dependencies - Stream implementation dependencies.
/// \return A valid stream on success, \c nullptr when initialisation failed.
std::unique_ptr<radio_iio_tx_stream> create_iio_tx_stream(const radio_iio_tx_stream::stream_description&  description,
                                                          const radio_iio_tx_stream::stream_dependencies& dependencies);

} // namespace ocudu
