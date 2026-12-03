// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/phy/lower/lower_phy_factory.h"
#include "ocudu/radio/radio_factory.h"
#include <memory>

namespace ocudu {

class task_executor;
struct lower_phy_configuration;

/// \brief Creates the lower physical layer factory of the SDR Radio Unit.
///
/// OCUDU defines it unless \c OCUDU_HAS_LOWER_PHY_PLUGIN is defined for the \c ocudu_ru_sdr target, in which case a
/// plugin library linked to the target defines it.
///
/// \param[in] config               Lower physical layer configuration.
/// \param[in] prach_async_executor Asynchronous PRACH processing executor.
/// \return A valid lower physical layer factory.
std::shared_ptr<lower_phy_factory> create_ru_sdr_lower_phy_factory(const lower_phy_configuration& config,
                                                                   task_executor&                 prach_async_executor);

/// \brief Decorates the radio factory of the SDR Radio Unit.
///
/// Lets a lower physical layer plugin wrap the radio factory, for example to provide radio capabilities that its lower
/// physical layer uses. OCUDU returns \c base unless \c OCUDU_HAS_LOWER_PHY_PLUGIN is defined for the \c ocudu_ru_sdr
/// target. The SDR Radio Unit calls it before adding its own radio decorators.
///
/// \param[in] base Radio factory of the device driver.
/// \return The radio factory to use, which can be \c base itself.
std::unique_ptr<radio_factory> decorate_ru_sdr_radio_factory(std::unique_ptr<radio_factory> base);

} // namespace ocudu
