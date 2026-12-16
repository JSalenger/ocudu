// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/ocudulog/ocudulog.h"
#include "ocudu/radio/capabilities/radio_rx_frequency_control.h"
#include "ocudu/radio/capabilities/radio_rx_gain_control.h"
#include "ocudu/radio/capabilities/radio_tx_frequency_control.h"
#include "ocudu/radio/capabilities/radio_tx_gain_control.h"
#include "ocudu/radio/radio_session.h"
#include <atomic>
#include <iio.h>
#include <memory>
#include <utility>
#include <vector>

namespace ocudu {

class radio_iio_device;
class radio_iio_phy_device;

/// IIO radio session dependencies.
struct radio_session_iio_impl_dependencies {
  /// Radio event notifier.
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

  radio_session_iio_impl(const radio_session_iio_impl&)            = delete;
  radio_session_iio_impl(radio_session_iio_impl&&)                 = delete;
  radio_session_iio_impl& operator=(const radio_session_iio_impl&) = delete;
  radio_session_iio_impl& operator=(radio_session_iio_impl&&)      = delete;

  /// Indicates whether the radio session was initialized successfully.
  [[nodiscard]] bool is_successful() const { return (state.load() == states::successful_init); }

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

  /// IIO session state.
  enum class states { uninitialized = 0, successful_init, stop };
  /// Stream and channel indices of a port, as first and second.
  using port_to_stream_channel = std::pair<unsigned, unsigned>;

  /// RF logger.
  ocudulog::basic_logger& logger;
  /// IIO context.
  ::iio_context* context = nullptr;
  /// Stream and channel indices of each transmit port.
  static_vector<port_to_stream_channel, RADIO_MAX_NOF_PORTS> tx_port_map;
  /// Stream and channel indices of each receive port.
  static_vector<port_to_stream_channel, RADIO_MAX_NOF_PORTS> rx_port_map;
  /// IIO devices (one per stream).
  std::vector<std::unique_ptr<radio_iio_device>> devices;
  /// Shared PHY device wrapper used by every stream for tuning.
  std::unique_ptr<radio_iio_phy_device> phy_device;
  /// Current session state.
  std::atomic<states> state{states::uninitialized};
};

} // namespace ocudu
