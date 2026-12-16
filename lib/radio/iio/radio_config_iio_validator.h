// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/radio/radio_configuration.h"

namespace ocudu {

/// \brief Radio configuration validator for IIO radios.
///
/// Validates that parameter values are generally valid (frequencies are positive, stream arguments match expected
/// patterns, etc.). For most of the parameters, it does not validate whether the underlying hardware supports the
/// requested values. The device wrapper checks them when it creates the session.
class radio_config_iio_config_validator : public radio_configuration::validator
{
public:
  // See interface for documentation.
  [[nodiscard]] bool is_configuration_valid(const radio_configuration::radio& config) const override;
};

} // namespace ocudu
