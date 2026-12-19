// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "radio_soapy_rx_stream.h"
#include "radio_soapy_tx_stream.h"
#include "ocudu/gateways/baseband/baseband_gateway.h"
#include <memory>

namespace ocudu {

/// Baseband gateway of the experimental SoapySDR radio. It holds a transmit and a receive stream.
class radio_soapy_baseband_gateway : public baseband_gateway
{
public:
  radio_soapy_baseband_gateway(SoapySDR::Device&                                device,
                               task_executor&                                   async_executor,
                               radio_event_notifier&                            notifier,
                               const radio_soapy_tx_stream::stream_description& tx_description,
                               const radio_soapy_rx_stream::stream_description& rx_description) :
    tx_stream(std::make_unique<radio_soapy_tx_stream>(device, tx_description, async_executor, notifier)),
    rx_stream(std::make_unique<radio_soapy_rx_stream>(device, rx_description, notifier))
  {
  }

  // See interface for documentation.
  baseband_gateway_transmitter& get_transmitter() override { return *tx_stream; }

  // See interface for documentation.
  baseband_gateway_receiver& get_receiver() override { return *rx_stream; }

  // See interface for documentation.
  unsigned get_transmitter_optimal_buffer_size() const override { return tx_stream->get_buffer_size(); }

  // See interface for documentation.
  unsigned get_receiver_optimal_buffer_size() const override { return rx_stream->get_buffer_size(); }

  radio_soapy_tx_stream& get_tx_stream() { return *tx_stream; }

  radio_soapy_rx_stream& get_rx_stream() { return *rx_stream; }

  /// Checks that both streams were successfully set up.
  bool is_successful() const { return tx_stream->is_successful() && rx_stream->is_successful(); }

private:
  std::unique_ptr<radio_soapy_tx_stream> tx_stream;
  std::unique_ptr<radio_soapy_rx_stream> rx_stream;
};

} // namespace ocudu
