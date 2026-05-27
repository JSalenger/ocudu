// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_session_iio_impl.h"
#include "helpers/iio_helper_functions.h"

using namespace ocudu;

/// Default RFIC label assumed when the user does not supply one via args.
static constexpr const char* default_rfic_type = "ad9361";

radio_session_iio_impl::radio_session_iio_impl(const radio_configuration::radio&          radio_config,
                                               const radio_session_iio_impl_dependencies& dependencies) :
  async_executor(dependencies.async_executor), notifier(dependencies.notifier), logger(dependencies.logger)
{
  logger.set_level(radio_config.log_level);

  // Parse device args.
  const iio_args_t parsed = parse_iio_args(radio_config.args, logger);

  // Open the libiio context.
  context = iio_context_create(parsed, logger);
  report_fatal_error_if_not(context,
                            "Failed to create libiio context with provided args '{}', parsed backend is '{}'",
                            radio_config.args,
                            parsed.backend);

  // Save the device type from the args.
  dev_type = parsed.rfic_type.empty() ? std::string(default_rfic_type) : parsed.rfic_type;

  // Create the PHY device used for RF parameters tuning.
  phy_device = std::make_unique<radio_iio_phy_device>(context, logger);
  report_fatal_error_if_not(phy_device, "Failed to create PHY device");

  if (!phy_device->is_successful()) {
    logger.error("[IIO] Radio session construction is incomplete; PHY device initialization was unsuccessful");

    return;
  }

  // Build per-stream radio device and the respective port maps.
  // SISO-only is enforced by the validator (one stream pair, one channel per stream).
  for (unsigned stream_id = 0, nof_streams = radio_config.tx_streams.size(); stream_id != nof_streams; ++stream_id) {
    const auto& tx_stream_cfg = radio_config.tx_streams[stream_id];
    const auto& rx_stream_cfg = radio_config.rx_streams[stream_id];

    auto dev_config = radio_iio_device::iio_dev_config{.device_id = stream_id,
                                                       .bw_Hz    = iio_srate_Hz_to_bw_Hz(radio_config.sampling_rate_Hz),
                                                       .srate_Hz = radio_config.sampling_rate_Hz,
                                                       .nof_tx_ports   = tx_stream_cfg.channels.size(),
                                                       .nof_rx_ports   = rx_stream_cfg.channels.size(),
                                                       .tx_stream_args = tx_stream_cfg.args,
                                                       .rx_stream_args = rx_stream_cfg.args};

    dev_config.tx_port_config.reserve(tx_stream_cfg.channels.size());
    for (const auto& tx_channel : tx_stream_cfg.channels) {
      dev_config.tx_port_config.push_back({tx_channel.gain_dB, tx_channel.freq.center_frequency_Hz});
    }

    dev_config.rx_port_config.reserve(rx_stream_cfg.channels.size());
    for (const auto& rx_channel : rx_stream_cfg.channels) {
      dev_config.rx_port_config.push_back({rx_channel.gain_dB, rx_channel.freq.center_frequency_Hz});
    }

    auto device =
        std::make_unique<radio_iio_device>(dev_config,
                                           radio_iio_device::iio_dev_dependencies{.async_executor = async_executor,
                                                                                  .notifier       = notifier,
                                                                                  .logger         = logger,
                                                                                  .context        = *context,
                                                                                  .phy_device     = *phy_device});
    if (device == nullptr || !device->is_successful()) {
      logger.warning("[IIO] Failed to create baseband streaming device");
      return;
    }

    // Populate the port maps in stream-major, channel-minor order to match the radio_management_plane convention.
    for (unsigned channel_id = 0, nof_tx_channels = tx_stream_cfg.channels.size(); channel_id != nof_tx_channels;
         ++channel_id) {
      tx_port_map.emplace_back(stream_id, channel_id);
    }
    for (unsigned channel_id = 0, nof_rx_channels = rx_stream_cfg.channels.size(); channel_id != nof_rx_channels;
         ++channel_id) {
      rx_port_map.emplace_back(stream_id, channel_id);
    }

    devices.emplace_back(std::move(device));
  }

  state.store(states::SUCCESSFUL_INIT);
}

radio_session_iio_impl::~radio_session_iio_impl()
{
  // Streams and devices destructors should release their iio_buffer handles before the iio_context is destroyed.

  // Clean up the IIO context.
  iio_context_cleanup(context, logger);
}

baseband_gateway& radio_session_iio_impl::get_baseband_gateway(unsigned stream_id)
{
  ocudu_assert(stream_id < devices.size(),
               "Stream identifier (i.e., {}) exceeds the number of baseband gateways (i.e., {})",
               stream_id,
               devices.size());
  return *devices[stream_id];
}

baseband_gateway_timestamp radio_session_iio_impl::read_current_time()
{
  // Path A (stock libiio): no hardware timestamping is available; the lower PHY relies on a software counter
  // maintained from the per-block sample count. For now return 0 and let the caller fall back to that path.
  // TODO(iio): implement Path B (read the Zynq custom-HDL timestamp register) when targeting that build.
  return 0;
}

void radio_session_iio_impl::start(baseband_gateway_timestamp init_time)
{
  ocudu_assert(state.load() == states::SUCCESSFUL_INIT,
               "Cannot start IIO session: the session has not been initialised successfully.");

  for (auto& device : devices) {
    device->get_rx_stream().start(init_time);
  }

  stream_start_required = false;
}

void radio_session_iio_impl::stop()
{
  for (auto& device : devices) {
    device->stop();
  }

  state.store(states::STOP);
}

bool radio_session_iio_impl::set_tx_gain(unsigned port_idx, double gain_dB)
{
  // TODO(iio): resolve port_idx through tx_port_map and delegate to phy_device->set_tx_gain(channel, gain_dB). Wired
  // up once the radio_iio_phy_device implementation lands.
  return false;
}

bool radio_session_iio_impl::set_rx_gain(unsigned port_idx, double gain_dB)
{
  // TODO(iio): resolve port_idx through rx_port_map and delegate to phy_device->set_rx_gain(channel, gain_dB). Wired
  // up once the radio_iio_phy_device implementation lands.
  return false;
}

bool radio_session_iio_impl::set_tx_freq(unsigned stream_id, double center_freq_Hz)
{
  // TODO(iio): delegate to phy_device->set_tx_lo_freq(center_freq_Hz). Wired up once the radio_iio_phy_device
  // implementation lands.
  return false;
}

bool radio_session_iio_impl::set_rx_freq(unsigned stream_id, double center_freq_Hz)
{
  // TODO(iio): delegate to phy_device->set_rx_lo_freq(center_freq_Hz). Wired up once the radio_iio_phy_device
  // implementation lands.
  return false;
}
