// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_session_iio_impl.h"
#include "helpers/iio_helper_functions.h"
#include "radio_iio_device.h"
#include "radio_iio_phy_device.h"

using namespace ocudu;

/// [Implementation-defined] Default AD936x TX RF port when the user does not specify an indexed "tx_port<N>" arg.
static constexpr const char* iio_default_tx_port = "A";

/// [Implementation-defined] Default AD936x RX RF port when the user does not specify an indexed "rx_port<N>" arg.
static constexpr const char* iio_default_rx_port = "B_BALANCED";

/// Default RFIC label assumed when the user does not supply one via args.
static constexpr const char* default_rfic_type = "ad9361";

/// Returns the RF port for the given channel index, falling back to \c default_port when no indexed key was supplied.
static std::string
resolve_rf_port(const std::unordered_map<unsigned, std::string>& ports, unsigned idx, const char* default_port)
{
  auto it = ports.find(idx);
  return (it != ports.end()) ? it->second : default_port;
}

/// \brief Builds the transmit port parameters of a stream, one entry per channel.
///
/// \param[in] channels Transmit channel configurations of the stream.
/// \param[in] ports    User-supplied AD936x TX RF ports, indexed by channel.
/// \return The transmit port parameters, ordered by channel index.
static std::vector<radio_iio_device::tx_port_params>
build_tx_port_params(span<const radio_configuration::channel>         channels,
                     const std::unordered_map<unsigned, std::string>& ports)
{
  std::vector<radio_iio_device::tx_port_params> port_params;
  port_params.reserve(channels.size());
  for (unsigned channel_id = 0, nof_channels = channels.size(); channel_id != nof_channels; ++channel_id) {
    const radio_configuration::channel& channel = channels[channel_id];
    port_params.push_back(
        radio_iio_device::tx_port_params{.tx_gain_dB        = channel.gain_dB,
                                         .tx_freq_Hz        = channel.freq.center_frequency_Hz,
                                         .dev_channel_index = channel_id,
                                         .rf_port           = resolve_rf_port(ports, channel_id, iio_default_tx_port)});
  }
  return port_params;
}

/// \brief Builds the receive port parameters of a stream, one entry per channel.
///
/// \param[in] channels Receive channel configurations of the stream.
/// \param[in] ports    User-supplied AD936x RX RF ports, indexed by channel.
/// \return The receive port parameters, ordered by channel index.
static std::vector<radio_iio_device::rx_port_params>
build_rx_port_params(span<const radio_configuration::channel>         channels,
                     const std::unordered_map<unsigned, std::string>& ports)
{
  std::vector<radio_iio_device::rx_port_params> port_params;
  port_params.reserve(channels.size());
  for (unsigned channel_id = 0, nof_channels = channels.size(); channel_id != nof_channels; ++channel_id) {
    const radio_configuration::channel& channel = channels[channel_id];
    port_params.push_back(
        radio_iio_device::rx_port_params{.rx_gain_dB        = channel.gain_dB,
                                         .rx_freq_Hz        = channel.freq.center_frequency_Hz,
                                         .dev_channel_index = channel_id,
                                         .rf_port           = resolve_rf_port(ports, channel_id, iio_default_rx_port)});
  }
  return port_params;
}

/// Returns true if any port of the given port map belongs to the given stream.
static bool is_stream_mapped(span<const std::pair<unsigned, unsigned>> port_map, unsigned stream_id)
{
  for (const std::pair<unsigned, unsigned>& port : port_map) {
    if (port.first == stream_id) {
      return true;
    }
  }
  return false;
}

radio_session_iio_impl::radio_session_iio_impl(const radio_configuration::radio&          radio_config,
                                               const radio_session_iio_impl_dependencies& dependencies) :
  logger(dependencies.logger)
{
  logger.set_level(radio_config.log_level);

  ocudu_assert(radio_config.tx_streams.size() == radio_config.rx_streams.size(),
               "The number of transmit streams (i.e., {}) and receive streams (i.e., {}) must be equal",
               radio_config.tx_streams.size(),
               radio_config.rx_streams.size());

  // Parse device args.
  iio_args_t parsed = parse_iio_args(radio_config.args, logger);

  // Open the libiio context.
  context = iio_context_create(parsed.backend, logger);
  report_fatal_error_if_not(context,
                            "Failed to create libiio context with provided args '{}', parsed backend is '{}'",
                            radio_config.args,
                            parsed.backend);

  // Create the PHY device used for RF parameters tuning. Fall back to the default RFIC type when the user does not
  // supply a "rfic_type" argument.
  phy_device = std::make_unique<radio_iio_phy_device>(
      *context, parsed.rfic_type.empty() ? std::string(default_rfic_type) : parsed.rfic_type, logger);
  report_fatal_error_if_not(phy_device, "Failed to create PHY device");

  // Build per-stream radio device and the respective port maps.
  // Note: SISO-only is enforced by the validator (one stream pair, one channel per stream).
  for (unsigned stream_id = 0, nof_streams = radio_config.tx_streams.size(); stream_id != nof_streams; ++stream_id) {
    span<const radio_configuration::channel> tx_channels = radio_config.tx_streams[stream_id].channels;
    span<const radio_configuration::channel> rx_channels = radio_config.rx_streams[stream_id].channels;

    // Populate the port maps in stream-major, channel-minor order to match the radio capability port-id convention.
    for (unsigned channel_id = 0, nof_tx_channels = tx_channels.size(); channel_id != nof_tx_channels; ++channel_id) {
      tx_port_map.emplace_back(stream_id, channel_id);
    }
    for (unsigned channel_id = 0, nof_rx_channels = rx_channels.size(); channel_id != nof_rx_channels; ++channel_id) {
      rx_port_map.emplace_back(stream_id, channel_id);
    }

    // Create baseband radio device responsible for transmitting/receiving samples.
    auto device = std::make_unique<radio_iio_device>(
        radio_iio_device::iio_dev_config{.bw_Hz          = get_iio_bw_Hz(radio_config.sampling_rate_Hz),
                                         .srate_Hz       = radio_config.sampling_rate_Hz,
                                         .tx_port_config = build_tx_port_params(tx_channels, parsed.tx_ports),
                                         .rx_port_config = build_rx_port_params(rx_channels, parsed.rx_ports),
                                         .enable_metrics = parsed.enable_metrics,
                                         .enable_tx_block_alignment = parsed.enable_tx_block_alignment,
                                         .enable_rx_block_alignment = parsed.enable_rx_block_alignment},
        radio_iio_device::iio_dev_dependencies{
            .notifier = dependencies.notifier, .logger = logger, .context = *context, .phy_device = *phy_device});
    if (device == nullptr || !device->is_successful()) {
      logger.warning("[IIO] Failed to create baseband streaming device");
      return;
    }

    devices.emplace_back(std::move(device));
  }

  state.store(states::successful_init);
}

radio_session_iio_impl::~radio_session_iio_impl()
{
  // Make sure streaming has stopped.
  stop();

  // Streams and devices release their iio_buffer handles on destruction, which must happen before the iio_context is
  // destroyed.
  devices.clear();
  phy_device.reset();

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
  // TODO: check if it's zynq timestamping FPGA design; otherwise (stock libiio), no hardware timestamping is available.

  // The zynq timestamping FPGA design gives the means to obtain timestamps. There is even a memory-mapped register with
  // the current clock count, but it won't be aligned to DMA packets/slots. Hence, we don't use it here. Initial timing
  // is part of the start() function of the Rx stream.
  return 0;
}

void radio_session_iio_impl::start(baseband_gateway_timestamp init_time)
{
  ocudu_assert(state.load() == states::successful_init,
               "Cannot start IIO session: the session has not been initialised successfully.");

  for (auto& device : devices) {
    device->get_rx_stream().start(init_time);
  }
}

void radio_session_iio_impl::stop()
{
  for (auto& device : devices) {
    device->stop();
  }

  state.store(states::stop);
}

bool radio_session_iio_impl::set_tx_gain(unsigned port_idx, double gain_dB)
{
  if (port_idx >= tx_port_map.size()) {
    logger.warning("[IIO] TX port index {} exceeds the number of ports {}.", port_idx, tx_port_map.size());
    return false;
  }

  // The port map resolves the port index into a (stream, channel) pair; the channel selects the PHY voltage channel.
  unsigned channel = tx_port_map[port_idx].second;
  return phy_device->set_tx_gain(channel, gain_dB);
}

bool radio_session_iio_impl::set_rx_gain(unsigned port_idx, double gain_dB)
{
  if (port_idx >= rx_port_map.size()) {
    logger.warning("[IIO] RX port index {} exceeds the number of ports {}.", port_idx, rx_port_map.size());
    return false;
  }

  unsigned channel = rx_port_map[port_idx].second;
  return phy_device->set_rx_gain(channel, gain_dB);
}

bool radio_session_iio_impl::set_tx_freq(unsigned stream_id, double center_freq_Hz)
{
  // The AD936x has a single TX local oscillator shared by every RF channel of the device, so the LO is programmed once
  // per direction rather than once per port.
  if (!is_stream_mapped(tx_port_map, stream_id)) {
    logger.warning("[IIO] TX stream id {} does not map to any port.", stream_id);
    return false;
  }

  return phy_device->set_tx_lo_freq(center_freq_Hz);
}

bool radio_session_iio_impl::set_rx_freq(unsigned stream_id, double center_freq_Hz)
{
  // The AD936x has a single RX local oscillator shared by every RF channel of the device, so the LO is programmed once
  // per direction rather than once per port.
  if (!is_stream_mapped(rx_port_map, stream_id)) {
    logger.warning("[IIO] RX stream id {} does not map to any port.", stream_id);
    return false;
  }

  return phy_device->set_rx_lo_freq(center_freq_Hz);
}
