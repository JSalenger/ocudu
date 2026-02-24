/*
 *
 * Copyright 2021-2024 Software Radio Systems Limited
 *
 * By using this file, you agree to the terms and conditions set
 * forth in the LICENSE file which can be found at the top level of
 * the distribution.
 *
 */

#include "radio_session_iio_impl.h"
#include "iio_helper_functions.h"
#include "radio_iio_device.h"
#include <regex>

using namespace ocudu;

radio_session_iio_impl::radio_session_iio_impl(const radio_configuration::radio& radio_config,
                                               task_executor&                    async_executor_,
                                               radio_event_notifier&             notifier_) :
  async_executor(async_executor_), notifier(notifier_), logger(ocudulog::fetch_basic_logger("RF"))
{
  // Set log level.
  logger.set_level(radio_config.log_level);

  if (radio_config.rx_streams.size() > MAX_NOF_STREAMS || (radio_config.tx_streams.size() > MAX_NOF_STREAMS)) {
    logger.error("[IIO] Only up to {} streams is currently supported.", MAX_NOF_STREAMS);
    return;
  }

  if (radio_config.rx_streams.size() != radio_config.tx_streams.size()) {
    logger.error("[IIO] The number of transmit streams (i.e., {}) must be "
                 "equal to the number of receive streams (i.e., {}).",
                 radio_config.tx_streams.size(),
                 radio_config.rx_streams.size());
    return;
  }

  for (const radio_configuration::stream& stream_config : radio_config.rx_streams) {
    if (stream_config.channels.size() > MAX_NOF_CHANNELS_PER_STREAM) {
      logger.error("[IIO] Only up to {} channels per stream is currently supported.", MAX_NOF_CHANNELS_PER_STREAM);
      return;
    }
  }

  for (const radio_configuration::stream& stream_config : radio_config.tx_streams) {
    if (stream_config.channels.size() > MAX_NOF_CHANNELS_PER_STREAM) {
      logger.error("[IIO] Only up to {} channels per stream is currently supported.", MAX_NOF_CHANNELS_PER_STREAM);
      return;
    }
  }

  // *** TBD: parse radio_config.args to search for other possible config
  // params?

  // Check the IIO device type.
  std::smatch match;
  std::regex  rfic_type_regex(R"(rfic_type=([a-zA-Z0-9]{1,}))");
  bool        has_rfic_type = std::regex_search(radio_config.args, match, rfic_type_regex);
  if (!has_rfic_type) {
    logger.error("[IIO] No RF IC type specified. The supported types are: 'ad9361'.");
    return;
  }
  dev_type = match[1].str();
  std::transform(dev_type.begin(), dev_type.end(), dev_type.begin(), ::tolower);
  if (dev_type != "ad9361") {
    logger.error("[IIO] Unsupported IIO device type '{}'. The supported types "
                 "are: 'ad9361'.",
                 dev_type);
    return;
  }

  // Try parsing a backend.
  std::regex backend_regex(R"(backend=([^,]*))");
  if (std::regex_search(radio_config.args, match, backend_regex)) {
    dev_backend = match[1].str();
    std::transform(dev_backend.begin(), dev_backend.end(), dev_backend.begin(), ::tolower);
    if (!iio_check_backend(dev_backend)) {
      logger.error("[IIO] Unsupported IIO backend type '{}'. The supported "
                   "types are: 'local:', 'xml:[path_to_file]', "
                   "'usb:[(optional)bus.addr.iface]' (default), "
                   "'ip:[(optional)addr:port]', and "
                   "'serial:[port,bdrate,(optional)config]'.",
                   dev_backend);
      return;
    }
  }

  // Set the IIO context configuration.
#ifdef IIO_LEGACY
  context = ::iio_create_context_from_uri(dev_backend.c_str());
  if (context == nullptr) {
    logger.error("[IIO] Couldn't create the IIO context with backend '{}' for "
                 "device type.",
                 dev_backend,
                 dev_type);
    return;
  }
#else
  ::iio_context_params iio_context_config;
  iio_context_config.timeout_ms = 0;      // *** TBD: Make this configurable? Take from radio config?
  iio_context_config.out        = stdout; // *** TBD: Point to log?
  iio_context_config.err        = stderr; // *** TBD: Point to log?
  if (radio_config.log_level == ocudulog::basic_levels::warning) {
    iio_context_config.log_level = ::iio_log_level::LEVEL_WARNING;
  } else if (radio_config.log_level == ocudulog::basic_levels::info) {
    iio_context_config.log_level = ::iio_log_level::LEVEL_INFO;
  } else if (radio_config.log_level == ocudulog::basic_levels::debug) {
    iio_context_config.log_level = ::iio_log_level::LEVEL_DEBUG;
  } else if (radio_config.log_level == ocudulog::basic_levels::error) {
    iio_context_config.log_level = ::iio_log_level::LEVEL_ERROR;
  } else {
    iio_context_config.log_level = ::iio_log_level::LEVEL_NOLOG;
  }
  iio_context_config.stderr_level    = iio_context_config.log_level;
  iio_context_config.timestamp_level = iio_context_config.log_level;

  // Acquire IIO context.
  context       = ::iio_create_context(&iio_context_config, dev_backend.c_str());
  int iio_error = ::iio_err(context);
  if (iio_error != 0) {
    context = nullptr;
    logger.error("[IIO] Couldn't create the IIO context. Error: '{}'.", iio_err_to_str(iio_error));
    return;
  }
#endif
  logger.debug("[IIO] Succesfully created the IIO context for device type {}. "
               "Backend: '{}'",
               dev_type,
               dev_backend);

  // Check there are enough IIO devices.
  unsigned nof_iio_devs = ::iio_context_get_devices_count(context);
  if (nof_iio_devs == 0) {
    logger.error("[IIO] No devices found for the current IIO context.");
    return;
  }
  logger.debug("[IIO] Found {} devices in the current IIO context.", nof_iio_devs);
  if ((nof_iio_devs < radio_config.tx_streams.size()) || (nof_iio_devs < radio_config.rx_streams.size())) {
    logger.error("[IIO] Found insufficient number of IIO devices ({}) to "
                 "deploy {} Rx and {} Tx streams.",
                 nof_iio_devs,
                 radio_config.rx_streams.size(),
                 radio_config.rx_streams.size());
    return;
  }

  // Populate the Tx and Rx port maps. These relate each radio port index with a
  // channel in a stream.
  for (unsigned stream_idx = 0; stream_idx != radio_config.tx_streams.size(); ++stream_idx) {
    const radio_configuration::stream& stream = radio_config.tx_streams[stream_idx];
    for (unsigned channel_idx = 0; channel_idx != stream.channels.size(); ++channel_idx) {
      // Save the stream and channel indexes for the port.
      tx_port_map.emplace_back(port_to_stream_channel(stream_idx, channel_idx));
    }
  }

  for (unsigned stream_idx = 0; stream_idx != radio_config.rx_streams.size(); ++stream_idx) {
    const radio_configuration::stream& stream = radio_config.rx_streams[stream_idx];
    for (unsigned channel_idx = 0; channel_idx != stream.channels.size(); ++channel_idx) {
      // Save the stream and channel indexes for the port.
      rx_port_map.emplace_back(port_to_stream_channel(stream_idx, channel_idx));
    }
  }

  // Configure the IIO device(s).
  // *** TBD: handle multiple devices and channels. For now hardcoded to single
  // device, single channel.
  radio_iio_device::iio_dev_config dev_config;
  dev_config.device_id    = 0;
  dev_config.nof_rx_ports = 1;
  dev_config.nof_tx_ports = 1;
  dev_config.context      = context;
  dev_config.iio_dev_type = dev_type;
  dev_config.srate_Hz     = static_cast<uint64_t>(radio_config.sampling_rate_Hz);
  dev_config.bw_Hz        = iio_srate_Hz_to_bw_Hz(dev_config.srate_Hz); // *** TBD: Get/infer from gNB config?

  radio_iio_device::tx_port_params tx_port_params;
  tx_port_params.tx_gain_dB = radio_config.tx_streams[0].channels[0].gain_dB;
  tx_port_params.tx_freq_Hz =
      radio_config.tx_streams[0].channels[0].freq.center_frequency_Hz; // *** TBD: OK? OR use 'lo_frequency_Hz'?
                                                                       // Both required?
  dev_config.tx_port_config.emplace_back(tx_port_params);

  radio_iio_device::rx_port_params rx_port_params;
  rx_port_params.rx_gain_dB = radio_config.rx_streams[0].channels[0].gain_dB;
  rx_port_params.rx_freq_Hz =
      radio_config.rx_streams[0].channels[0].freq.center_frequency_Hz; // *** TBD: OK? OR use 'lo_frequency_Hz'?
                                                                       // Both required?
  dev_config.rx_port_config.emplace_back(rx_port_params);

  // Configure the IIO device.
  devices.emplace_back(std::make_unique<radio_iio_device>(async_executor, notifier, dev_config, logger));
  if (!devices.back()->is_successful()) {
    logger.error("[IIO] Error initializing IIO device {} of type {}.", dev_config.device_id, dev_config.iio_dev_type);
    return;
  }

  // Transition to successfully initialized.
  state.store(states::SUCCESSFUL_INIT);
}

bool radio_session_iio_impl::set_tx_gain_iio(unsigned port_idx, double gain_dB)
{
  // *** TBD

  return true;
}

bool radio_session_iio_impl::set_rx_gain_iio(unsigned port_idx, double gain_dB)
{
  // *** TBD

  return true;
}

bool radio_session_iio_impl::set_tx_freq_iio(unsigned stream_id, double center_freq_Hz)
{
  // *** TBD

  return true;
}

bool radio_session_iio_impl::set_rx_freq_iio(unsigned stream_id, double center_freq_Hz)
{
  // *** TBD

  return true;
}

void radio_session_iio_impl::start(ocudu::baseband_gateway_timestamp init_time)
{
  // *** TBD
}

void radio_session_iio_impl::stop()
{
  // *** TBD
}

baseband_gateway_timestamp radio_session_iio_impl::read_current_time()
{
  // *** TBD
  uint64_t ts = 0;
  return ts;
}
