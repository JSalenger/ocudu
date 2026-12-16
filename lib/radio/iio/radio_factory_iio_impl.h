// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/radio/radio_factory.h"

namespace ocudu {

class radio_session;

namespace radio_configuration {
class validator;
} // namespace radio_configuration

/// Factory that builds IIO-backed radio sessions.
class radio_factory_iio_impl : public radio_factory
{
public:
  // See interface for documentation.
  [[nodiscard]] const radio_configuration::validator& get_configuration_validator() const override;

  // See interface for documentation.
  [[nodiscard]] std::unique_ptr<radio_session> create(const radio_configuration::radio& config,
                                                      task_executor&                    async_task_executor,
                                                      radio_event_notifier&             notifier) override;
};

} // namespace ocudu
