// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "iio_fpga_time_reader.h"
#include "ocudu/ocudulog/ocudulog.h"
#include <iio.h>
#include <memory>
#include <string>

namespace ocudu {

/// Interface used for reading the runtime status of FPGA blocks forming the TX/RX data path.
class radio_iio_fpga_status_reader : public iio_fpga_time_reader
{
public:
  virtual ~radio_iio_fpga_status_reader() = default;

  /// \brief Checks if there has been an RX DMA overflow for the specified RX device.
  ///
  /// \param[in] rx_device Pointer to the RX IIO device to check for DMA overflow.
  /// \return true if an RX DMA overflow has occurred, false otherwise.
  virtual bool is_rx_dma_overflow(::iio_device* rx_device) const = 0;

  /// \brief Checks if there has been a TX DMA underflow for the specified TX device.
  ///
  /// \param[in] tx_device Pointer to the TX IIO device to check for DMA underflow.
  /// \return true if a TX DMA overflow has occurred, false otherwise.
  virtual bool is_tx_dma_underflow(::iio_device* tx_device) const = 0;

  /// \brief Checks for late packets reported by the timestamping DAC FIFO block.
  /// \return true if a late packet has been detected, false otherwise.
  virtual bool is_tx_packet_late() const = 0;
};

/// \brief Wrapper around the AD936x PHY device exposed by libiio.
///
/// The PHY device class provides access to the AD936x tunable parameters, exposed via the IIO subsystem (typically by
/// the "ad9361-phy" device). The following parameters can typically be tuned:
/// - LO frequencies,
/// - baseband sampling rate,
/// - analog bandwidth,
/// - RF port routing,
/// - channel gains.
///
/// The two streaming devices (cf-ad9361-lpc for RX and cf-ad9361-dds-core-lpc for TX) carry only the DMA channels.
class radio_iio_phy_device
{
public:
  /// \brief Constructs the PHY wrapper.
  /// \param[in] context_  Open IIO context that already references the PHY device.
  /// \param[in] rfic_type IIO-defined name for the selected RFIC type.
  /// \param[in] logger_   Shared RF logger.
  radio_iio_phy_device(::iio_context* context_, const std::string& rfic_type_, ocudulog::basic_logger& logger_);

  /// Writes \c sampling_frequency on both RX and TX PHY voltage channels.
  bool set_sampling_rate(double srate_Hz) const;

  /// Writes \c rf_bandwidth on both RX and TX PHY voltage channels.
  bool set_bandwidth(double bw_Hz) const;

  /// Writes the TX LO frequency on the TX altvoltage channel.
  bool set_tx_lo_freq(double freq_Hz) const;

  /// Writes the RX LO frequency on the RX altvoltage channel.
  bool set_rx_lo_freq(double freq_Hz) const;

  /// Writes \c hardwaregain on the TX PHY voltage channel.
  bool set_tx_gain(unsigned channel, double gain_dB) const;

  /// Writes \c hardwaregain on the RX PHY voltage channel.
  bool set_rx_gain(unsigned channel, double gain_dB) const;

  /// Writes \c rf_port_select on the TX PHY voltage channel for the given port index.
  bool set_tx_port(unsigned channel, const std::string& port_id) const;

  /// Writes \c rf_port_select on the RX PHY voltage channel for the given port index.
  bool set_rx_port(unsigned channel, const std::string& port_id) const;

  /// Returns the RFIC type.
  const char* get_rfic_type() { return rfic_type.data(); }

  /// Returns reference to the FPGA status reader.
  const radio_iio_fpga_status_reader& get_fpga_status_reader() const { return *fpga_status_reader; }

private:
  /// Pointer to the AD936x PHY IIO device, owned by the IIO context.
  ::iio_device* phy_device = nullptr;
  /// PHY name of the RFIC this class is interfacing.
  std::string rfic_type;
  /// RF logger.
  ocudulog::basic_logger& logger;
  /// Backend-specific FPGA status reader ('local' libiio backend variant owns the mapped AXI control block).
  std::unique_ptr<radio_iio_fpga_status_reader> fpga_status_reader;
};

} // namespace ocudu
