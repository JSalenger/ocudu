// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_factory_iio_impl.h"
#include "radio_config_iio_validator.h"
#include "radio_session_iio_impl.h"

using namespace ocudu;

std::unique_ptr<radio_session> radio_factory_iio_impl::create(const radio_configuration::radio& config,
                                                              task_executor&                    async_task_executor,
                                                              radio_event_notifier&             notifier)
{
  auto session = std::make_unique<radio_session_iio_impl>(
      config,
      radio_session_iio_impl_dependencies{
          .async_executor = async_task_executor, .notifier = notifier, .logger = ocudulog::fetch_basic_logger("RF")});
  if (!session || !session->is_successful()) {
    return nullptr;
  }

  return session;
}

const radio_configuration::validator& radio_factory_iio_impl::get_configuration_validator() const
{
  static radio_config_iio_config_validator config_validator;
  return config_validator;
}
