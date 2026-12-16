// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_iio_phy_device.h"
#include "helpers/iio_helper_functions.h"
#include "helpers/iio_mmap_register_block.h"
#include "ocudu/adt/expected.h"
#include "ocudu/support/error_handling.h"
#include <memory>
#include <string_view>

using namespace ocudu;

/// AD936x DMA status register address (shared between RX overflow and TX underflow indications).
static constexpr uint32_t adi_axi_user_interface_status_register = 0x80000088;

/// RX overflow indication bit in the DMA status register.
static constexpr uint32_t adi_rx_overflow_bit = 0x4;

/// TX underflow indication bit in the DMA status register.
static constexpr uint32_t adi_tx_underflow_bit = 0x1;

/// libiio backend name reported for the local (running on SoC) backend.
static constexpr std::string_view iio_local_backend_name = "local";

/// \brief Physical base address of the AXI control block (device tree node 'srs_axi_control@9c430000').
///
/// \note The implementation details are available in the zynq_timestamping project:
/// https://github.com/srsran/zynq_timestamping/blob/main/projects/zcu102/src/bd/design_1.tcl
/// https://github.com/srsran/zynq_timestamping/blob/main/ip/common/RTL_code/srs_axi_control.vhd
///
/// The register offsets below decode as addr[10:7] = block base ('srs_axi_control' = 0b0111) and addr[6:2] = register
/// index, as per srs_axi_control.vhd.
static constexpr uint64_t axi_control_base_address = 0x9c430000;

/// Size in bytes of the AXI control register block (device tree 'reg' length).
static constexpr size_t axi_control_map_size = 0x2000;

/// \brief Byte offset of the read-only DAC (TX) late-flag status register within the AXI control block.
///
/// \note As per https://github.com/srsran/zynq_timestamping/blob/main/ip/common/RTL_code/srs_axi_control.vhd:
/// - a DAC FIFO late flag is placed in register 0 at this offset;
/// - the flag is latched on a late event and self-clears when read.
static constexpr unsigned axi_control_dac_late_flag_register_offset = 0x380;

/// TX late-flag bit within the Timestamping DAC FIFO late-flag register.
static constexpr uint32_t axi_control_dac_late_flag_bit = 0x1;

/// \brief Byte offset of the read-only register holding the 32 LSBs of the 64-bit FPGA sample counter.
///
/// \note As per https://github.com/srsran/zynq_timestamping/blob/main/ip/common/RTL_code/srs_axi_control.vhd:
/// - the 32 LSBs are placed in register 5 and the 32 MSBs in register 6;
/// - both registers track the live counter value and are not latched together, so a read may tear across a carry.
static constexpr unsigned axi_control_timestamp_lsb_register_offset = 0x394;

/// Byte offset of the read-only register holding the 32 MSBs of the 64-bit FPGA sample counter.
static constexpr unsigned axi_control_timestamp_msb_register_offset = 0x398;

/// Width in bits of each FPGA sample counter register.
static constexpr unsigned axi_control_timestamp_register_width = 32;

/// Maximum number of attempts to obtain a consistent reading of the FPGA sample counter.
static constexpr unsigned axi_control_timestamp_max_read_attempts = 3;

namespace {

/// \brief FPGA status checks shared by the local and remote backends.
///
/// Both use the ADI DMA status register exposed through the libiio device register interface.
class iio_fpga_status_reader_base : public radio_iio_fpga_status_reader
{
public:
  // See interface for documentation.
  bool is_rx_dma_overflow(::iio_device& rx_device) const override;

  // See interface for documentation.
  bool is_tx_dma_underflow(::iio_device& tx_device) const override;
};

/// Remote backend: the AXI control registers are unreachable, so DAC FIFO late packets cannot be detected.
class iio_fpga_status_reader_remote : public iio_fpga_status_reader_base
{
public:
  // See interface for documentation.
  bool is_tx_packet_late() const override;

  // See interface for documentation.
  std::optional<uint64_t> get_fpga_time() const override;
};

/// Local backend: owns the mapped AXI control block memory and reads its DAC FIFO late-flag register.
class iio_fpga_status_reader_local : public iio_fpga_status_reader_base
{
public:
  explicit iio_fpga_status_reader_local(iio_mmap_register_block axi_control_) : axi_control(std::move(axi_control_)) {}

  // See interface for documentation.
  bool is_tx_packet_late() const override;

  // See interface for documentation.
  std::optional<uint64_t> get_fpga_time() const override;

private:
  iio_mmap_register_block axi_control;
};

/// Input and output 'voltage' channels of the PHY device.
struct iio_txrx_channels {
  /// Output (TX) channel.
  ::iio_channel* tx = nullptr;
  /// Input (RX) channel.
  ::iio_channel* rx = nullptr;
};

} // namespace

bool iio_fpga_status_reader_base::is_rx_dma_overflow(::iio_device& rx_device) const
{
  uint32_t status = 0;
  if (::iio_device_reg_read(&rx_device, adi_axi_user_interface_status_register, &status) != 0) {
    return false;
  }
  if ((status & adi_rx_overflow_bit) == 0) {
    return false;
  }
  // Clear the overflow bit and notify the event.
  ::iio_device_reg_write(&rx_device, adi_axi_user_interface_status_register, status);
  return true;
}

bool iio_fpga_status_reader_base::is_tx_dma_underflow(::iio_device& tx_device) const
{
  uint32_t status = 0;
  if (::iio_device_reg_read(&tx_device, adi_axi_user_interface_status_register, &status) != 0) {
    return false;
  }
  if ((status & adi_tx_underflow_bit) == 0) {
    return false;
  }
  // Clear the underflow bit and notify the event.
  ::iio_device_reg_write(&tx_device, adi_axi_user_interface_status_register, status);
  return true;
}

bool iio_fpga_status_reader_remote::is_tx_packet_late() const
{
  return false;
}

std::optional<uint64_t> iio_fpga_status_reader_remote::get_fpga_time() const
{
  return std::nullopt;
}

bool iio_fpga_status_reader_local::is_tx_packet_late() const
{
  // The late-flag register latches a late event and self-clears on this read.
  return (axi_control.read_u32(axi_control_dac_late_flag_register_offset) & axi_control_dac_late_flag_bit) != 0;
}

std::optional<uint64_t> iio_fpga_status_reader_local::get_fpga_time() const
{
  // The LSB and MSB registers are not latched together. The reading is consistent if the MSB does not change while
  // reading the LSB.
  uint32_t msb = axi_control.read_u32(axi_control_timestamp_msb_register_offset);
  for (unsigned i_attempt = 0; i_attempt != axi_control_timestamp_max_read_attempts; ++i_attempt) {
    uint32_t lsb      = axi_control.read_u32(axi_control_timestamp_lsb_register_offset);
    uint32_t msb_next = axi_control.read_u32(axi_control_timestamp_msb_register_offset);
    if (msb_next == msb) {
      return (static_cast<uint64_t>(msb) << axi_control_timestamp_register_width) | lsb;
    }
    msb = msb_next;
  }
  return std::nullopt;
}

/// \brief Builds the FPGA status reader matching the libiio backend.
///
/// The AXI control block is only reachable via /dev/mem when the app runs on the SoC hosting the zynq_timestamping FPGA
/// design. The libiio calls it a 'local' backend. On remote backends like USB or Ethernet, or when the mapping fails, a
/// reader without late detection is returned.
static std::unique_ptr<radio_iio_fpga_status_reader> make_fpga_status_reader(::iio_context&          context,
                                                                             ocudulog::basic_logger& logger)
{
  const char* backend_name = ::iio_context_get_name(&context);
  if (backend_name == nullptr || backend_name != iio_local_backend_name) {
    logger.debug("[IIO] Backend is '{}', not 'local'; TX-late detection disabled",
                 backend_name != nullptr ? backend_name : "unknown");
    return std::make_unique<iio_fpga_status_reader_remote>();
  }

  iio_mmap_register_block axi_control(axi_control_base_address, axi_control_map_size, logger);
  if (!axi_control.is_valid()) {
    logger.warning("[IIO] AXI control block mapping failed; TX-late detection disabled");
    return std::make_unique<iio_fpga_status_reader_remote>();
  }

  logger.info("[IIO] Mapped AXI control block at {:#x}", axi_control_base_address);
  return std::make_unique<iio_fpga_status_reader_local>(std::move(axi_control));
}

/// Finds the input and output 'voltage' channels with the given index in the PHY device.
static expected<iio_txrx_channels, std::string> find_voltage_channels(::iio_device* phy_device, unsigned index)
{
  expected<::iio_channel*, std::string> tx_channel = find_voltage_channel(phy_device, index, true);
  if (!tx_channel.has_value()) {
    return make_unexpected(tx_channel.error());
  }

  expected<::iio_channel*, std::string> rx_channel = find_voltage_channel(phy_device, index, false);
  if (!rx_channel.has_value()) {
    return make_unexpected(rx_channel.error());
  }

  return iio_txrx_channels{.tx = *tx_channel, .rx = *rx_channel};
}

radio_iio_phy_device::radio_iio_phy_device(::iio_context&          context_,
                                           std::string             rfic_type_,
                                           ocudulog::basic_logger& logger_) :
  rfic_type(std::move(rfic_type_)), logger(logger_)
{
  // Check if the requested RFIC is supported and try to find a PHY device.
  if (!check_iio_rfic_support(rfic_type)) {
    fmt::print("[IIO] Unsupported RFIC type '{}'.\n", rfic_type);
    list_supported_iio_rfic();
    return;
  }

  phy_device = ::iio_context_find_device(&context_, fmt::format("{}-phy", rfic_type).c_str());
  report_fatal_error_if_not(phy_device, "[IIO] Couldn't find the '{}' PHY device", rfic_type);

  fpga_status_reader = make_fpga_status_reader(context_, logger);
}

/// Rate and bandwidth are device-wide on the AD936x, channel 0 (according to libiio examples) covers the whole device.
static constexpr unsigned device_wide_channel = 0;

bool radio_iio_phy_device::set_sampling_rate(double srate_Hz) const
{
  // The sampling rate must be programmed on both the TX (output) and RX (input) PHY voltage channels.
  expected<iio_txrx_channels, std::string> channels = find_voltage_channels(phy_device, device_wide_channel);
  if (!channels.has_value()) {
    logger.warning("{}", channels.error());
    return false;
  }

  long long srate = static_cast<long long>(srate_Hz);
  if (!iio_attr_write_longlong_checked(device_wide_channel, channels->tx, "sampling_frequency", srate, logger)) {
    return false;
  }
  if (!iio_attr_write_longlong_checked(device_wide_channel, channels->rx, "sampling_frequency", srate, logger)) {
    return false;
  }

  return true;
}

bool radio_iio_phy_device::set_bandwidth(double bw_Hz) const
{
  // The analog bandwidth must be programmed on both the TX (output) and RX (input) PHY voltage channels.
  expected<iio_txrx_channels, std::string> channels = find_voltage_channels(phy_device, device_wide_channel);
  if (!channels.has_value()) {
    logger.warning("{}", channels.error());
    return false;
  }

  long long bw = static_cast<long long>(bw_Hz);
  if (!iio_attr_write_longlong_checked(device_wide_channel, channels->tx, "rf_bandwidth", bw, logger)) {
    return false;
  }
  if (!iio_attr_write_longlong_checked(device_wide_channel, channels->rx, "rf_bandwidth", bw, logger)) {
    return false;
  }

  return true;
}

bool radio_iio_phy_device::set_tx_lo_freq(double freq_Hz) const
{
  // AD936x \c altvoltage channel index carrying the TX local oscillator.
  constexpr unsigned iio_tx_lo_altvoltage_index = 1u;

  // The AD936x has a single TX local oscillator shared by every RF channel; it is tuned via the altvoltage1 output
  // channel regardless of the requested RF channel index.
  expected<::iio_channel*, std::string> lo_channel = find_altvoltage_channel(phy_device, iio_tx_lo_altvoltage_index);
  if (!lo_channel.has_value()) {
    logger.warning("{}", lo_channel.error());
    return false;
  }

  return iio_attr_write_longlong_checked(
      iio_tx_lo_altvoltage_index, *lo_channel, "frequency", static_cast<long long>(freq_Hz), logger);
}

bool radio_iio_phy_device::set_rx_lo_freq(double freq_Hz) const
{
  // AD936x \c altvoltage channel index carrying the RX local oscillator.
  constexpr unsigned iio_rx_lo_altvoltage_index = 0;

  // The AD936x has a single RX local oscillator shared by every RF channel; it is tuned via the altvoltage0 output
  // channel regardless of the requested RF channel index.
  expected<::iio_channel*, std::string> lo_channel = find_altvoltage_channel(phy_device, iio_rx_lo_altvoltage_index);
  if (!lo_channel.has_value()) {
    logger.warning("{}", lo_channel.error());
    return false;
  }

  return iio_attr_write_longlong_checked(
      iio_rx_lo_altvoltage_index, *lo_channel, "frequency", static_cast<long long>(freq_Hz), logger);
}

bool radio_iio_phy_device::set_tx_gain(unsigned channel, double gain_dB) const
{
  expected<::iio_channel*, std::string> tx_channel = find_voltage_channel(phy_device, channel, true);
  if (!tx_channel.has_value()) {
    logger.warning("{}", tx_channel.error());
    return false;
  }

  // The AD936x exposes the transmit gain as an attenuation in negative dB. To follow the ADI's convention, the
  // user-provided gain must be shifted by this amount so that the value programmed into \c hardwaregain represents the
  // attenuation.
  constexpr double iio_tx_gain_offset_dB = 89.0;

  long long gain = static_cast<long long>(gain_dB - iio_tx_gain_offset_dB);
  return iio_attr_write_longlong_checked(channel, *tx_channel, "hardwaregain", gain, logger);
}

bool radio_iio_phy_device::set_rx_gain(unsigned channel, double gain_dB) const
{
  expected<::iio_channel*, std::string> rx_channel = find_voltage_channel(phy_device, channel, false);
  if (!rx_channel.has_value()) {
    logger.warning("{}", rx_channel.error());
    return false;
  }

  // Make sure that the channel is not using an automatic AGC mode.
  if (!iio_attr_write_string_checked(channel, *rx_channel, "gain_control_mode", "manual", logger)) {
    return false;
  }

  return iio_attr_write_longlong_checked(channel, *rx_channel, "hardwaregain", static_cast<long long>(gain_dB), logger);
}

bool radio_iio_phy_device::set_tx_port(unsigned channel, std::string_view port_id) const
{
  expected<::iio_channel*, std::string> tx_channel = find_voltage_channel(phy_device, channel, true);
  if (!tx_channel.has_value()) {
    logger.warning("{}", tx_channel.error());
    return false;
  }

  return iio_attr_write_string_checked(channel, *tx_channel, "rf_port_select", std::string(port_id), logger);
}

bool radio_iio_phy_device::set_rx_port(unsigned channel, std::string_view port_id) const
{
  expected<::iio_channel*, std::string> rx_channel = find_voltage_channel(phy_device, channel, false);
  if (!rx_channel.has_value()) {
    logger.warning("{}", rx_channel.error());
    return false;
  }

  return iio_attr_write_string_checked(channel, *rx_channel, "rf_port_select", std::string(port_id), logger);
}
