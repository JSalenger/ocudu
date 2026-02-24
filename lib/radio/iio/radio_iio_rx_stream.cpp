/*
 *
 * Copyright 2021-2025 Software Radio Systems Limited
 *
 * By using this file, you agree to the terms and conditions set
 * forth in the LICENSE file which can be found at the top level of
 * the distribution.
 *
 */

#include "radio_iio_rx_stream.h"
#include "iio_metadata.h"
#include "ocudu/gateways/baseband/buffer/baseband_gateway_buffer_writer_view.h"

using namespace ocudu;

// *** TBD: hardcoded buffer size. Make configurable and use meaningful default
// values.
constexpr unsigned NOF_BUFFER_BLOCKS  = 1;
constexpr unsigned NOF_BUFFER_SAMPLES = 7680 + IIO_HEADER_LENGTH;

radio_iio_rx_stream::radio_iio_rx_stream(const stream_description& description,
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

  // Acquire Rx streaming device.
  rx_device = ::iio_context_find_device(context, "cf-ad9361-lpc");
  if (rx_device == nullptr) {
    logger.error("[IIO] No Rx streaming IIO devices found.");
    return;
  }
  logger.debug("[IIO] Found new Rx IIO: type {}.", iio_stream_type);

  // Configure PHY channel.
  ::iio_device*  iio_stream_phy = nullptr;
  ::iio_channel* rx_channel     = nullptr;
  unsigned       channel_id     = 0; // *** TBD: Hardcoded. Init from config.

  // *** TBD: This is common to both Tx and Rx. Generate in 'radio_session' and
  // pass?
  iio_stream_phy = ::iio_context_find_device(context, "ad9361-phy");
  if (iio_stream_phy == nullptr) {
    logger.error("[IIO] Couldn't get PHY for IIO device type {}.", iio_stream_type);
    return;
  }

  // *** TBD: Nof channels needs parsing. Hardcoded to single channel for now.

  // Adjust the number of Rx channels of the current stream.
  rx_i.resize(1);
  rx_q.resize(1);

  // *** TBD: Start of loop for channels. For now hardcoded to single channel.
  // Fix usage of 'channel_id' (beware that in some instances - e.g., LO - '0'
  // and '1' need to be hardcoded).

  rx_channel = ::iio_device_find_channel(iio_stream_phy, iio_get_channel_name("voltage", channel_id).c_str(), false);
  if (rx_channel == nullptr) {
    logger.error("[IIO] Couldn't get PHY for IIO device type {} and Rx channel {}.", iio_stream_type, channel_id);
    return;
  }

  if (!iio_attr_write_error_check(channel_id, rx_channel, "rf_port_select", rf_port_id, logger)) {
    return;
  }

  if (!iio_longlong_attr_write_error_check(
          channel_id, rx_channel, "rf_bandwidth", static_cast<long long>(bw_Hz), logger)) {
    return;
  }

  if (!iio_longlong_attr_write_error_check(
          channel_id, rx_channel, "sampling_frequency", static_cast<long long>(srate_Hz), logger)) {
    return;
  }

  // Configure LO channel.
  rx_channel = ::iio_device_find_channel(iio_stream_phy, iio_get_channel_name("altvoltage", 0).c_str(), true);
  if (rx_channel == nullptr) {
    logger.error("[IIO] Couldn't get LO for IIO device type {} and Rx channel {}.", iio_stream_type, channel_id);
    return;
  }

  if (!iio_longlong_attr_write_error_check(
          channel_id, rx_channel, "frequency", static_cast<long long>(lo_freq_Hz), logger)) {
    return;
  }

  // *** TBD: Fix multiple channels for I/Q (hardcoded to '0' and '1' now).

  // Initialize Rx streaming IIO channels.
  rx_i[0] = ::iio_device_find_channel(rx_device, iio_get_channel_name("voltage", 0).c_str(), false);
  if (rx_i[0] == nullptr) {
    rx_i[0] = ::iio_device_find_channel(rx_device, iio_get_channel_name("altvoltage", 0).c_str(), false);
  }
  if (rx_i[0] == nullptr) {
    logger.error("[IIO] Couldn't get I-channel for IIO device type {} and Rx "
                 "channel {}.",
                 iio_stream_type,
                 channel_id);
    return;
  }
  rx_q[0] = ::iio_device_find_channel(rx_device, iio_get_channel_name("voltage", 1).c_str(), false);
  if (rx_q[0] == nullptr) {
    rx_q[0] = ::iio_device_find_channel(rx_device, iio_get_channel_name("altvoltage", 1).c_str(), false);
  }
  if (rx_q[0] == nullptr) {
    logger.error("[IIO] Couldn't get Q-channel for IIO device type {} and Rx "
                 "channel {}.",
                 iio_stream_type,
                 channel_id);
    return;
  }
  logger.debug("[IIO] Rx channel initialized succesfully: id={}, "
               "rf_port_id={}, bw={}, s_f={}, lo_f={}.",
               channel_id,
               rf_port_id,
               bw_Hz,
               srate_Hz,
               lo_freq_Hz);

#ifdef IIO_LEGACY
  // Enable the RX streaming channel.
  ::iio_channel_enable(rx_i[0]);
  ::iio_channel_enable(rx_q[0]);
  logger.debug("[IIO] Rx streaming channel {} enabled succesfully for IIO "
               "device type {}.",
               channel_id,
               iio_stream_type);

  // Create an IIO buffer for the Rx stream.
  // *** TBD: hardcoded values. See if needs to be made configurable.
  size_t nof_samples = static_cast<size_t>(NOF_BUFFER_BLOCKS * NOF_BUFFER_SAMPLES);
  ;
  bool cyclic_buff = false;
  rx_stream        = ::iio_device_create_buffer(rx_device, nof_samples, cyclic_buff);
  if (rx_stream == nullptr) {
    logger.error("[IIO] Unable to create a Rx streamer for IIO device type {} "
                 "[buffer size={}, cyclic={}].",
                 iio_stream_type,
                 nof_samples,
                 cyclic_buff);
    return;
  }

  // Retrieve the sample size from the IIO device.
  // *** TBD: Return size is in bytes. Add comment?
  rx_sample_size = ::iio_device_get_sample_size(rx_device);
#else
  // Create a channel mask for the Rx streaming IIO channel.
  rx_mask = ::iio_create_channels_mask(::iio_device_get_channels_count(rx_device));
  if (rx_mask == nullptr) {
    logger.error("[IIO] Unable to create a Rx channel mask for IIO device type {}.", iio_stream_type);
    return;
  }

  // Enable the RX streaming channel.
  ::iio_channel_enable(rx_i[0], rx_mask);
  ::iio_channel_enable(rx_q[0], rx_mask);
  logger.debug("[IIO] Rx streaming channel {} enabled succesfully for IIO "
               "device type {}.",
               channel_id,
               iio_stream_type);

  // *** TBD: hardcoded values. See if needs to be made configurable.

  // Create an IIO buffer for the Rx stream.
  ::iio_buffer_params buffer_config;
  buffer_config.idx           = 0;
  buffer_config.dma_allocator = ::iio_buffer_dma_allocator::IIO_DMA_ALLOCATOR_SYSTEM;
  for (unsigned ix = 0, ix_last = 64; ix != ix_last; ++ix) {
    buffer_config.__rsrv[ix] = 0;
  }
  rx_buffer     = ::iio_device_create_buffer(rx_device, &buffer_config, rx_mask);
  int iio_error = ::iio_err(rx_buffer);
  if (iio_error != 0) {
    rx_buffer = nullptr;
    logger.error("[IIO] Unable to create a Rx buffer for IIO device type {}. Error: {}",
                 iio_stream_type,
                 iio_err_to_str(iio_error));
    return;
  }

  // *** TBD: hardcoded values. Make configurable.

  // Create the IIO Rx stream.
  rx_stream = ::iio_buffer_create_stream(rx_buffer, NOF_BUFFER_BLOCKS, NOF_BUFFER_SAMPLES);
  iio_error = ::iio_err(rx_stream);
  if (iio_error != 0) {
    logger.error("[IIO] Unable to create a Rx stream for IIO device type {}. Error: {}",
                 iio_stream_type,
                 iio_err_to_str(iio_error));
    return;
  }

  // Retrieve the sample size from the IIO device.
  // *** TBD: Return size is in bytes. Add comment?
  rx_sample_size = ::iio_device_get_sample_size(rx_device, rx_mask);
#endif

  // Ready to stream Rx samples.
  state = radio_iio_rx_stream::rx_states::SUCCESSFUL_INIT;
}

// See interface for documentation.
baseband_gateway_receiver::metadata radio_iio_rx_stream::receive(baseband_gateway_buffer_writer& data)
{
  // *** TBD
  metadata rx_metadata = {};
#ifdef IIO_v10_FOUND
  const ::iio_block* rx_block;
#endif

  // Offset for writing to the output data.
  unsigned writing_offset     = 0;
  unsigned nof_output_samples = data.get_nof_samples();
  unsigned ptr_incr_samples   = rx_sample_size / sizeof(int16_t);

  ocudu_assert(nof_output_samples != 0, "The baseband buffer number of samples cannot be zero.");

  while (writing_offset != nof_output_samples) {
#ifdef IIO_LEGACY
    // Refill Rx buffer.
    ssize_t nof_rx_bytes = ::iio_buffer_refill(rx_stream);
    if (nof_rx_bytes < 0) {
      // *** TBD: handle error
      logger.error(
          "[IIO] Unable to receive {} bytes of samples from IIO device type {}", nof_rx_bytes, iio_stream_type);
      return rx_metadata;
    }
#else
    // Retrieve pointer to read block of samples.
    rx_block      = ::iio_stream_get_next_block(rx_stream);
    int iio_error = ::iio_err(rx_block);
    if (iio_error != 0) {
      // *** TBD: handle error.
      logger.error("[IIO] Unable to receive new block of samples from IIO "
                   "device type {}. Error: {}",
                   iio_stream_type,
                   iio_err_to_str(iio_error));
      return rx_metadata;
    }
#endif

    // *** TBD: Use alignment buffer (most likely case won't have matching read
    // (block) and requested data sizes).

    // *** TBD: handle more than one port. Hardcoded to single port for now.

    // *** TBD: check that increase of the read buffer with IIO_HEADER_LENGTH is
    // enough to manage the extra header metadata words.

    // Write the port samples into the buffer.
    unsigned channel_id = 0;
#ifdef IIO_LEGACY
    int16_t* start_data_ptr = static_cast<int16_t*>(::iio_buffer_first(rx_stream, rx_i[0]));
    int16_t* end_data_ptr   = static_cast<int16_t*>(::iio_buffer_end(rx_stream));
#else
    int16_t* start_data_ptr = static_cast<int16_t*>(::iio_block_first(rx_block, rx_i[0]));
    int16_t* end_data_ptr   = static_cast<int16_t*>(::iio_block_end(rx_block));
#endif
    unsigned                   nof_samples_block   = (end_data_ptr - start_data_ptr) / ptr_incr_samples;
    unsigned                   nof_current_samples = std::min(nof_samples_block, nof_output_samples - writing_offset);
    unsigned                   nof_total_samples   = nof_current_samples + IIO_HEADER_LENGTH;
    baseband_gateway_timestamp current_timestamp;
    bool                       header_parsed = false;
    unsigned                   header_sample = 0;
    uint32_t                   timestamp_lsb;
    span<ci16_t>               port_data =
        data.get_channel_buffer(channel_id).subspan(writing_offset, writing_offset + nof_current_samples);
    int16_t* data_ptr = start_data_ptr;
    for (unsigned sample_ix = 0, last_sample_ix = nof_total_samples; sample_ix != last_sample_ix; ++sample_ix) {
      // A 8-sample metadata header is heading each block of samples read from
      // the IIO device.
      if (!header_parsed) {
        uint32_t header_word = (((static_cast<uint32_t>(data_ptr[1]) << 16) & 0xFFFF0000) |
                                ((static_cast<uint32_t>(data_ptr[0])) & 0xFFFF));
        if (header_sample < 6) {
          // Validate the known header-sync values.
          if (header_word != IIO_HEADER_WORD[header_sample]) {
            // *** TBD: handle error.*/
            logger.error("[IIO] Misaligned packet received from IIO device "
                         "type {}. Sync-header metadata word {} not "
                         "matching (expected {}, received {} [{}] [{}]).",
                         iio_stream_type,
                         header_sample,
                         IIO_HEADER_WORD[header_sample],
                         header_word);
            return rx_metadata;
          }
        } else if (header_sample == 6) {
          timestamp_lsb = header_word;
        } else {
          // Extract the 64-bit timestamp from the metadata header.
          current_timestamp = (((static_cast<uint64_t>(data_ptr[1]) << 48) & 0xFFFF000000000000) |
                               ((static_cast<uint64_t>(data_ptr[0])) & 0x0000FFFF00000000) |
                               ((static_cast<uint64_t>(timestamp_lsb)) & 0x00000000FFFFFFFF));
          header_parsed     = true;

          // Set the output timestamp if writing the first sample to the output
          // buffer.
          if (writing_offset == 0) {
            // *** TBD: the timestamp returned by the firmware (FPGA) will
            // actually be a clock-tick count (multiple of
            //          the sampling frequency, as expected). Still, probalby
            //          some translation is still required to sync it with the
            //          host (e.g., map the value for the first ever received
            //          timestamp from the firmware to get an offset).
            rx_metadata.ts = current_timestamp;
          }
        }
        ++header_sample;
      } else {
        // Extract new I/Q data sample.
        port_data[writing_offset] = {static_cast<int16_t>(data_ptr[0]), static_cast<int16_t>(data_ptr[1])};
        ++writing_offset;
      }

      // Update the IIO Rx buffer pointer.
      data_ptr += ptr_incr_samples;
    }
  }

  return rx_metadata;
}

unsigned radio_iio_rx_stream::get_buffer_size() const
{
  // *** TBD
  return NOF_BUFFER_BLOCKS * NOF_BUFFER_SAMPLES;
}

void radio_iio_rx_stream::start(baseband_gateway_timestamp init_time)
{
  // *** TBD
}

void radio_iio_rx_stream::stop()
{
  // *** TBD
}

void radio_iio_rx_stream::wait_stop()
{
  // *** TBD
}

bool radio_iio_rx_stream::init_successful()
{
  return state.load() == rx_states::SUCCESSFUL_INIT;
}
