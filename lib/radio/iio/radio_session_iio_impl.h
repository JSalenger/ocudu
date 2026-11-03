// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "radio_iio_device.h"
#include "radio_iio_phy_device.h"
#include "ocudu/ocudulog/ocudulog.h"
#include "ocudu/radio/capabilities/radio_rx_frequency_control.h"
#include "ocudu/radio/capabilities/radio_rx_gain_control.h"
#include "ocudu/radio/capabilities/radio_tx_frequency_control.h"
#include "ocudu/radio/capabilities/radio_tx_gain_control.h"
#include "ocudu/radio/radio_session.h"
#include <atomic>
#include <memory>
#include <vector>

namespace ocudu {

/// Aggregates IIO session implementation dependencies.
struct radio_session_iio_impl_dependencies {
  /// A task executor to perform asynchronous tasks.
  task_executor& async_executor;
  /// Provides a radio event notification handler.
  radio_event_notifier& notifier;
  /// RF logger.
  ocudulog::basic_logger& logger;
};

/// Radio session based on IIO that implements the capabilities registry and the data plane.
class radio_session_iio_impl : public radio_session,
                               private radio_capabilities_registry,
                               private radio_tx_gain_control,
                               private radio_rx_gain_control,
                               private radio_tx_frequency_control,
                               private radio_rx_frequency_control
{
public:
  /// \brief Constructs a radio session based on IIO.
  ///
  /// \param[in] radio_config - Provides the required parameters to start an IIO-based radio session.
  /// \param[in] dependencies - Session implementation dependencies.
  ///
  /// \note Use is_successful() to check that the instance was successfully initialized.
  radio_session_iio_impl(const radio_configuration::radio&          radio_config,
                         const radio_session_iio_impl_dependencies& dependencies);

  ~radio_session_iio_impl() override;

  /// Indicates whether the radio session was initialised successfully.
  bool is_successful() const { return (state.load() == states::SUCCESSFUL_INIT); }

  // See interface for documentation.
  radio_capabilities_registry& get_capabilities_registry() override { return *this; }

  // See interface for documentation.
  baseband_gateway& get_baseband_gateway(unsigned stream_id) override;

  // See interface for documentation.
  baseband_gateway_timestamp read_current_time() override;

  // See interface for documentation.
  void start(baseband_gateway_timestamp init_time) override;

  // See interface for documentation.
  void stop() override;

private:
  // See the radio_tx_gain_control interface for documentation.
  bool set_tx_gain(unsigned port_idx, double gain_dB) override;

  // See the radio_rx_gain_control interface for documentation.
  bool set_rx_gain(unsigned port_idx, double gain_dB) override;

  // See the radio_tx_frequency_control interface for documentation.
  bool set_tx_freq(unsigned stream_id, double center_freq_Hz) override;

  // See the radio_rx_frequency_control interface for documentation.
  bool set_rx_freq(unsigned stream_id, double center_freq_Hz) override;

  // See the radio_capabilities_registry interface for documentation.
  void* query(radio_capability_key key) override
  {
    if (key == get_radio_capability_key<radio_tx_gain_control>()) {
      return static_cast<radio_tx_gain_control*>(this);
    }
    if (key == get_radio_capability_key<radio_rx_gain_control>()) {
      return static_cast<radio_rx_gain_control*>(this);
    }
    if (key == get_radio_capability_key<radio_tx_frequency_control>()) {
      return static_cast<radio_tx_frequency_control*>(this);
    }
    if (key == get_radio_capability_key<radio_rx_frequency_control>()) {
      return static_cast<radio_rx_frequency_control*>(this);
    }
    return nullptr;
  }

  /// Enumerates possible IIO session states.
  enum class states { UNINITIALIZED = 0, SUCCESSFUL_INIT, STOP };
  /// Maps ports to (stream, channel) indexes.
  using port_to_stream_channel = std::pair<unsigned, unsigned>;

  /// Asynchronous executor.
  task_executor& async_executor;
  /// Event notifier.
  radio_event_notifier& notifier;
  /// RF logger.
  ocudulog::basic_logger& logger;
  /// IIO context.
  ::iio_context* context = nullptr;
  /// Indexes the transmitter port indexes into stream and channel index as first and second.
  static_vector<port_to_stream_channel, RADIO_MAX_NOF_PORTS> tx_port_map;
  /// Indexes the receiver port indexes into stream and channel index as first and second.
  static_vector<port_to_stream_channel, RADIO_MAX_NOF_PORTS> rx_port_map;
  /// IIO devices (one per stream).
  std::vector<std::unique_ptr<radio_iio_device>> devices;
  /// Shared PHY device wrapper used by every stream for tuning.
  std::unique_ptr<radio_iio_phy_device> phy_device;
  /// Indicates the current state.
  std::atomic<states> state{states::UNINITIALIZED};
  /// IIO device type label parsed from the configuration args.
  std::string dev_type;
  /// Indicates if the RX streams require a start.
  bool stream_start_required = true;
};

} // namespace ocudu
