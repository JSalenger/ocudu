// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "radio_config_soapy_validator.h"
#include "radio_soapy_baseband_gateway.h"
#include "ocudu/adt/static_vector.h"
#include "ocudu/radio/capabilities/radio_rx_frequency_control.h"
#include "ocudu/radio/capabilities/radio_rx_gain_control.h"
#include "ocudu/radio/capabilities/radio_tx_frequency_control.h"
#include "ocudu/radio/capabilities/radio_tx_gain_control.h"
#include "ocudu/radio/radio_factory.h"
#include <SoapySDR/Device.hpp>

namespace ocudu {

/// \brief Radio session based on SoapySDR.
///
/// \warning Experimental. It is meant to try the SDRs that SoapySDR supports, and it has only been tested with a
/// loopback device. The timing of the transmission relies on the hardware timestamps of the SoapySDR driver.
class radio_session_soapy_impl : public radio_session,
                                 private radio_capabilities_registry,
                                 private radio_tx_gain_control,
                                 private radio_rx_gain_control,
                                 private radio_tx_frequency_control,
                                 private radio_rx_frequency_control
{
public:
  radio_session_soapy_impl(const radio_configuration::radio& radio_config,
                           task_executor&                    async_executor,
                           radio_event_notifier&             notifier);

  ~radio_session_soapy_impl() override;

  /// Indicates that the session was initialized successfully.
  bool is_successful() const { return is_init_successful; }

  // See interface for documentation.
  radio_capabilities_registry& get_capabilities_registry() override { return *this; }

  // See interface for documentation.
  baseband_gateway& get_baseband_gateway(unsigned stream_id) override
  {
    ocudu_assert(stream_id < bb_gateways.size(),
                 "Stream identifier (i.e., {}) exceeds the number of baseband gateways (i.e., {})",
                 stream_id,
                 bb_gateways.size());
    return *bb_gateways[stream_id];
  }

  // See interface for documentation.
  void start(baseband_gateway_timestamp init_time) override;

  // See interface for documentation.
  void stop() override;

  // See interface for documentation.
  baseband_gateway_timestamp read_current_time() override;

private:
  /// Maps ports to stream and channel indexes.
  using port_to_stream_channel = std::pair<unsigned, unsigned>;

  bool set_gain(int direction, unsigned port_idx, double gain_dB);
  bool set_freq(int direction, unsigned port_idx, double freq_Hz);

  /// Applies the clock and time source settings. Returns false on error.
  bool configure_clock(const radio_configuration::clock_sources& clock);

  /// Applies the per channel arguments, i.e., antenna and bandwidth. Returns false on error.
  bool apply_channel_args(int direction, unsigned port_idx, const std::string& args);

  // See the radio_tx_gain_control interface for documentation.
  bool set_tx_gain(unsigned port_idx, double gain_dB) override;
  bool set_rx_gain(unsigned port_idx, double gain_dB) override;
  bool set_tx_freq(unsigned stream_id, double center_freq_Hz) override;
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

  bool                                                       is_init_successful = false;
  bool                                                       has_hardware_time  = false;
  double                                                     sampling_rate_Hz   = 0.0;
  SoapySDR::Device*                                          device             = nullptr;
  static_vector<port_to_stream_channel, RADIO_MAX_NOF_PORTS> tx_port_map;
  static_vector<port_to_stream_channel, RADIO_MAX_NOF_PORTS> rx_port_map;
  /// Declared last, so that the streams close before the device does.
  std::vector<std::unique_ptr<radio_soapy_baseband_gateway>> bb_gateways;
};

/// Factory of the experimental SoapySDR radio sessions.
class radio_factory_soapy_impl : public radio_factory
{
public:
  // See interface for documentation.
  const radio_configuration::validator& get_configuration_validator() const override
  {
    static radio_config_soapy_config_validator config_validator;
    return config_validator;
  }

  // See interface for documentation.
  std::unique_ptr<radio_session> create(const radio_configuration::radio& config,
                                        task_executor&                    async_task_executor,
                                        radio_event_notifier&             notifier) override;
};

} // namespace ocudu
