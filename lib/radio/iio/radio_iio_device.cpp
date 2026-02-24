/*
 *
 * Copyright 2021-2024 Software Radio Systems Limited
 *
 * By using this file, you agree to the terms and conditions set
 * forth in the LICENSE file which can be found at the top level of
 * the distribution.
 *
 */

#include "radio_iio_device.h"

using namespace ocudu;

radio_iio_device::radio_iio_device(task_executor&          async_executor,
                                   radio_event_notifier&   notifier,
                                   const iio_dev_config&   config_,
                                   ocudulog::basic_logger& logger_) :
  config(config_), logger(logger_)
{
  // Set the basic device configuration parameters.
  dev_id       = config.device_id;
  nof_tx_ports = config.nof_tx_ports;
  nof_rx_ports = config.nof_rx_ports;

  // Configure the Tx stream.
  radio_iio_tx_stream::stream_description tx_stream_config;
  tx_stream_config.bw_Hz           = config.bw_Hz;
  tx_stream_config.context         = config.context;
  tx_stream_config.iio_stream_type = config.iio_dev_type;
  tx_stream_config.srate_Hz        = config.srate_Hz;
  // *** TBD: HANDLE MULTIPLE CHANNELS. FOR NOW HARDCODED TO SINGLE CHANNEL.
  // *** TBD: MAKE PORT ID CONFIGURABLE.
  tx_stream_config.rf_port_id = "A";
  tx_stream_config.lo_freq_Hz = config.tx_port_config[0].tx_freq_Hz;

  // Configure the Rx stream.
  radio_iio_rx_stream::stream_description rx_stream_config;
  rx_stream_config.bw_Hz           = config.bw_Hz;
  rx_stream_config.context         = config.context;
  rx_stream_config.iio_stream_type = config.iio_dev_type;
  rx_stream_config.srate_Hz        = config.srate_Hz;
  // *** TBD: HANDLE MULTIPLE CHANNELS. FOR NOW HARDCODED TO SINGLE CHANNEL.
  // *** TBD: MAKE PORT ID CONFIGURABLE.
  rx_stream_config.rf_port_id = "B_BALANCED";
  rx_stream_config.lo_freq_Hz = config.rx_port_config[0].rx_freq_Hz;

  // Create and initialize Tx and Rx streams.
  tx_stream = std::make_unique<radio_iio_tx_stream>(tx_stream_config, notifier, logger);
  if (!tx_stream || !tx_stream->init_successful()) {
    logger.error(
        "[IIO] Error initializing Tx stream for IIO device {} of type {}.", dev_id, tx_stream_config.iio_stream_type);
    return;
  }

  rx_stream = std::make_unique<radio_iio_rx_stream>(rx_stream_config, notifier, logger);
  if (!rx_stream || !rx_stream->init_successful()) {
    logger.error(
        "[IIO] Error initializing Rx stream for IIO device {} of type {}.", dev_id, rx_stream_config.iio_stream_type);
    return;
  }

  // *** TBD: SET INITIAL TX GAIN.
  // *** TBD: SET INITIAL RX GAIN.

  state.store(device_states::SUCCESSFUL_INIT);
}
