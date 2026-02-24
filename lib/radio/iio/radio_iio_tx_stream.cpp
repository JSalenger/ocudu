/*
 *
 * Copyright 2021-2025 Software Radio Systems Limited
 *
 * By using this file, you agree to the terms and conditions set
 * forth in the LICENSE file which can be found at the top level of
 * the distribution.
 *
 */

#include "radio_iio_tx_stream.h"
#include "iio_metadata.h"
#include "ocudu/gateways/baseband/buffer/baseband_gateway_buffer_reader_view.h"

using namespace ocudu;

// *** TBD: hardcoded buffer size. Make configurable and use meaningful default
// values.
constexpr unsigned NOF_BUFFER_BLOCKS  = 1;
constexpr unsigned NOF_BUFFER_SAMPLES = 7680 + IIO_HEADER_LENGTH;

radio_iio_tx_stream::radio_iio_tx_stream(const stream_description& description,
                                         radio_event_notifier&     notifier_,
                                         ocudulog::basic_logger&   logger_) :
  bw_Hz(description.bw_Hz),
  srate_Hz(description.srate_Hz),
  lo_freq_Hz(description.lo_freq_Hz),
  rf_port_id(description.rf_port_id),
  iio_stream_type(description.iio_stream_type),
  context(description.context),
  notifier(notifier_),
  logger(logger_)
{
  // *** Note that currently only AD936X-based IIO devices are supported ***

  // Acquire Tx streaming device.
  tx_device = ::iio_context_find_device(context, "cf-ad9361-dds-core-lpc");
  if (tx_device == nullptr) {
    logger.error("[IIO] No Tx streaming IIO devices found.");
    return;
  }
  logger.debug("[IIO] Found new Tx IIO: type {}.", iio_stream_type);

  // Configure PHY channel.
  ::iio_device*  iio_stream_phy = nullptr;
  ::iio_channel* tx_channel     = nullptr;
  unsigned       channel_id     = 0; // *** TBD: Hardcoded. Init from config.

  // *** TBD: This is common to both Tx and Rx. Generate in 'radio_session' and
  // pass?
  iio_stream_phy = ::iio_context_find_device(context, "ad9361-phy");
  if (iio_stream_phy == nullptr) {
    logger.error("[IIO] Couldn't get PHY for IIO device type {}.", iio_stream_type);
    return;
  }

  // *** TBD: Nof channels needs parsing. Hardcoded to single channel for now.

  // Adjust the number of Tx channels of the current stream.
  tx_i.resize(1);
  tx_q.resize(1);

  // *** TBD: Start of loop for channels. For now hardcoded to single channel.
  // Fix usage of 'channel_id' (beware that in some instances - e.g., LO - '0'
  // and '1' need to be hardcoded).

  tx_channel = ::iio_device_find_channel(iio_stream_phy, iio_get_channel_name("voltage", channel_id).c_str(), true);
  if (tx_channel == nullptr) {
    logger.error("[IIO] Couldn't get PHY for IIO device type {} and Tx channel {}.", iio_stream_type, channel_id);
    return;
  }

  if (!iio_attr_write_error_check(channel_id, tx_channel, "rf_port_select", rf_port_id, logger)) {
    return;
  }

  if (!iio_longlong_attr_write_error_check(
          channel_id, tx_channel, "rf_bandwidth", static_cast<long long>(bw_Hz), logger)) {
    return;
  }

  if (!iio_longlong_attr_write_error_check(
          channel_id, tx_channel, "sampling_frequency", static_cast<long long>(srate_Hz), logger)) {
    return;
  }

  // Configure LO channel.
  tx_channel = ::iio_device_find_channel(iio_stream_phy, iio_get_channel_name("altvoltage", 1).c_str(), true);
  if (tx_channel == nullptr) {
    logger.error("[IIO] Couldn't get LO for IIO device type {} and Tx channel {}.", iio_stream_type, channel_id);
    return;
  }

  if (!iio_longlong_attr_write_error_check(
          channel_id, tx_channel, "frequency", static_cast<long long>(lo_freq_Hz), logger)) {
    return;
  }

  // *** TBD: Fix multiple channels for I/Q (hardcoded to '0' and '1' now).

  // Initialize Tx streaming IIO channels.
  tx_i[0] = ::iio_device_find_channel(tx_device, iio_get_channel_name("voltage", 0).c_str(), true);
  if (tx_i[0] == nullptr) {
    tx_i[0] = ::iio_device_find_channel(tx_device, iio_get_channel_name("altvoltage", 0).c_str(), true);
  }
  if (tx_i[0] == nullptr) {
    logger.error("[IIO] Couldn't get I-channel for IIO device type {} and Tx "
                 "channel {}.",
                 iio_stream_type,
                 channel_id);
    return;
  }
  tx_q[0] = ::iio_device_find_channel(tx_device, iio_get_channel_name("voltage", 1).c_str(), true);
  if (tx_q[0] == nullptr) {
    tx_q[0] = ::iio_device_find_channel(tx_device, iio_get_channel_name("altvoltage", 1).c_str(), true);
  }
  if (tx_q[0] == nullptr) {
    logger.error("[IIO] Couldn't get Q-channel for IIO device type {} and Tx "
                 "channel {}.",
                 iio_stream_type,
                 channel_id);
    return;
  }
  logger.debug("[IIO] Tx channel initialized succesfully: id={}, "
               "rf_port_id={}, bw={}, s_f={}, lo_f={}.",
               channel_id,
               rf_port_id,
               bw_Hz,
               srate_Hz,
               lo_freq_Hz);

#ifdef IIO_LEGACY
  // Enable the TX streaming channel.
  ::iio_channel_enable(tx_i[0]);
  ::iio_channel_enable(tx_q[0]);
  logger.debug("[IIO] Tx streaming channel {} enabled succesfully for IIO "
               "device type {}.",
               channel_id,
               iio_stream_type);

  //***TBD: if backend is 'usb' or 'ip' (network context), increase number of
  // allocated IIO buffers
  ::iio_device_set_kernel_buffers_count(tx_device, 32);

  // Create an IIO buffer for the Tx stream.
  // *** TBD: hardcoded values. See if needs to be made configurable.
  size_t nof_samples = static_cast<size_t>(NOF_BUFFER_BLOCKS * NOF_BUFFER_SAMPLES);
  bool   cyclic_buff = false;
  tx_stream          = ::iio_device_create_buffer(tx_device, nof_samples, cyclic_buff);
  if (tx_stream == nullptr) {
    logger.error("[IIO] Unable to create a Tx streamer for IIO device type {} "
                 "[buffer size={}, cyclic={}].",
                 iio_stream_type,
                 nof_samples,
                 cyclic_buff);
    return;
  }

  // Retrieve the sample size from the IIO device.
  tx_sample_size = ::iio_device_get_sample_size(tx_device);
#else
  // Create a channel mask for the Tx streaming IIO channel.
  tx_mask = ::iio_create_channels_mask(::iio_device_get_channels_count(tx_device));
  if (tx_mask == nullptr) {
    logger.error("[IIO] Unable to create a Tx channel mask for IIO device type "
                 "{}. Number of detected channels: {}",
                 iio_stream_type,
                 ::iio_device_get_channels_count(tx_device));
    return;
  }

  // Enable the TX streaming channel.
  ::iio_channel_enable(tx_i[0], tx_mask);
  ::iio_channel_enable(tx_q[0], tx_mask);
  logger.debug("[IIO] Tx streaming channel {} enabled succesfully for IIO "
               "device type {}.",
               channel_id,
               iio_stream_type);

  // *** TBD: hardcoded values. See if needs to be made configurable.

  // Create an IIO buffer for the Tx stream.
  ::iio_buffer_params buffer_config;
  buffer_config.idx           = 0;
  buffer_config.dma_allocator = ::iio_buffer_dma_allocator::IIO_DMA_ALLOCATOR_SYSTEM;
  for (unsigned ix = 0, ix_last = 64; ix != ix_last; ++ix) {
    buffer_config.__rsrv[ix] = 0;
  }
  tx_buffer     = ::iio_device_create_buffer(tx_device, &buffer_config, tx_mask);
  int iio_error = ::iio_err(tx_buffer);
  if (iio_error != 0) {
    tx_buffer = nullptr;
    logger.error("[IIO] Unable to create a Tx buffer for IIO device type {}. Error: {}",
                 iio_stream_type,
                 iio_err_to_str(iio_error));
    return;
  }

  // *** TBD: hardcoded values. Make configurable.

  // Create the IIO Tx stream.
  tx_stream = ::iio_buffer_create_stream(tx_buffer, NOF_BUFFER_BLOCKS, NOF_BUFFER_SAMPLES);
  iio_error = ::iio_err(tx_stream);
  if (iio_error != 0) {
    logger.error("[IIO] Unable to create a Tx stream for IIO device type {}. Error: {}",
                 iio_stream_type,
                 iio_err_to_str(iio_error));
    return;
  }

  // Retrieve the sample size from the IIO device.
  tx_sample_size = ::iio_device_get_sample_size(tx_device, tx_mask);
#endif

  // Ready to stream Tx samples.
  state = radio_iio_tx_stream::tx_states::SUCCESSFUL_INIT;
}

void radio_iio_tx_stream::transmit(const baseband_gateway_buffer_reader&        data,
                                   const baseband_gateway_transmitter_metadata& metadata)
{
#ifdef IIO_v10_FOUND
  const ::iio_block* tx_block;
#endif

  // Offset for reading from the input data.
  unsigned nof_data_samples = data.get_nof_samples();
  unsigned reading_offset   = 0;
  unsigned ptr_incr_samples = tx_sample_size / sizeof(int16_t);

  while (reading_offset != nof_data_samples) {
#ifdef IIO_LEGACY
    // Schedule Tx buffer.
    ssize_t nof_tx_bytes = ::iio_buffer_push(tx_stream);
    if (nof_tx_bytes < 0) {
      // *** TBD: handle error
      logger.error("[IIO] Unable to transmit {} bytes of samples from IIO "
                   "device type {}",
                   nof_tx_bytes,
                   iio_stream_type);
      return;
    }
#else
    // Retrieve pointer to write block of samples.
    tx_block      = ::iio_stream_get_next_block(tx_stream);
    int iio_error = ::iio_err(tx_block);
    if (iio_error != 0) {
      // *** TBD: handle error.
      logger.error("[IIO] Unable to transmit new block of samples from IIO "
                   "device type {}. Error: {}",
                   iio_stream_type,
                   iio_err_to_str(iio_error));
      return;
    }
#endif

    // *** TBD: use alignment buffer? Most likely case won't have matching write
    // (block) and requested data sizes.

    // *** TBD: handle more than one port. Hardcoded to single port for now.

    // *** TBD: check that increase of the write buffer with IIO_HEADER_LENGTH
    // is enough to manage the extra header metadata words.

    // Read the port samples from the buffer.
    unsigned channel_id = 0;
#ifdef IIO_LEGACY
    int16_t* start_data_ptr = static_cast<int16_t*>(::iio_buffer_first(tx_stream, tx_i[0]));
    int16_t* end_data_ptr   = static_cast<int16_t*>(::iio_buffer_end(tx_stream));
#else
    int16_t* start_data_ptr = static_cast<int16_t*>(::iio_block_first(tx_block, tx_i[0]));
    int16_t* end_data_ptr   = static_cast<int16_t*>(::iio_block_end(tx_block));
#endif
    unsigned           nof_samples_block   = (end_data_ptr - start_data_ptr) / ptr_incr_samples;
    unsigned           nof_current_samples = std::min(nof_samples_block, nof_data_samples - reading_offset);
    unsigned           nof_total_samples   = nof_current_samples + IIO_HEADER_LENGTH;
    bool               header_inserted     = false;
    unsigned           header_sample       = 0;
    span<const ci16_t> port_data =
        data.get_channel_buffer(channel_id).subspan(reading_offset, reading_offset + nof_current_samples);
    int16_t* data_ptr = start_data_ptr;
    for (unsigned sample_ix = 0, last_sample_ix = nof_total_samples; sample_ix != last_sample_ix; ++sample_ix) {
      // A 8-sample metadata header is heading each block of samples written to
      // the IIO device.
      if (!header_inserted) {
        if (header_sample < 6) {
          // Write the known header-sync values.
          data_ptr[0] = static_cast<uint16_t>((IIO_HEADER_WORD[header_sample] >> 16) & 0x0000FFFF);
          data_ptr[1] = static_cast<uint16_t>(IIO_HEADER_WORD[header_sample] & 0x0000FFFF);
        } else if (header_sample == 6) {
          // *** TBD: the timestamp returned by the firmware (FPGA) will
          // actually be a clock-tick count (multiple of the
          //      sampling frequency, as expected). Still, probalby some
          //      translation is still required to sync it with the host (e.g.,
          //      map the value for the first ever received timestamp from the
          //      firmware to get an offset).

          // Insert the 32 LSBs of the current timestamp.
          data_ptr[0] = static_cast<uint16_t>((metadata.ts >> 16) & 0x000000000000FFFF);
          data_ptr[1] = static_cast<uint16_t>(metadata.ts & 0x000000000000FFFF);
        } else {
          // *** TBD: the timestamp returned by the firmware (FPGA) will
          // actually be a clock-tick count (multiple of the
          //      sampling frequency, as expected). Still, probalby some
          //      translation is still required to sync it with the host (e.g.,
          //      map the value for the first ever received timestamp from the
          //      firmware to get an offset).

          // Insert the 32 MSBs of the current timestamp.
          data_ptr[0]     = static_cast<uint16_t>((metadata.ts >> 32) & 0x000000000000FFFF);
          data_ptr[1]     = static_cast<uint16_t>((metadata.ts >> 48) & 0x000000000000FFFF);
          header_inserted = true;
        }
        ++header_sample;
      } else {
        data_ptr[0] = port_data[reading_offset].real();
        data_ptr[1] = port_data[reading_offset].imag();
        ++reading_offset;
      }

      // Update the IIO Tx buffer pointer.
      data_ptr += ptr_incr_samples;
    }
  }

  // *** TBD: detect & handle lates (based on timestamp).
}

unsigned radio_iio_tx_stream::get_buffer_size() const
{
  // *** TBD
  return NOF_BUFFER_BLOCKS * NOF_BUFFER_SAMPLES;
}

void radio_iio_tx_stream::stop()
{
  // *** TBD
}

void radio_iio_tx_stream::wait_stop()
{
  // *** TBD
}

bool radio_iio_tx_stream::init_successful()
{
  return state.load() == tx_states::SUCCESSFUL_INIT;
}
