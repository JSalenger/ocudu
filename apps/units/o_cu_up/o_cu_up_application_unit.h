// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "apps/units/application_unit.h"
#include "apps/units/o_cu_up/o_cu_up_builder.h"

namespace ocudu {

namespace ocuup {
class cu_up_executor_mapper;
} // namespace ocuup

class cu_up_pcap_executor_mapper;
struct o_cu_up_unit_config;

/// O-RAN CU-UP application unit interface.
class o_cu_up_application_unit : public application_unit
{
public:
  ~o_cu_up_application_unit() override = default;

  /// Creates an O-RAN CU-UP using the given dependencies.
  virtual o_cu_up_unit create_o_cu_up_unit(const o_cu_up_unit_dependencies& dependencies) = 0;

  /// Validates the configuration of this application unit. Returns true on success, otherwise false.
  virtual bool on_configuration_validation(bool tracing_enabled) const = 0;

  /// Returns the O-RAN CU-UP unit configuration of this O-RAN CU-UP application unit.
  virtual o_cu_up_unit_config&       get_o_cu_up_unit_config()       = 0;
  virtual const o_cu_up_unit_config& get_o_cu_up_unit_config() const = 0;

  /// \brief Returns the CU-UP executor mapper of this O-RAN CU-UP application unit.
  ///
  /// The executor mappers must be created with create_executor_mappers() before calling this method.
  /// It must not be called after create_o_cu_up_unit(), which transfers the mappers to the worker manager.
  virtual ocuup::cu_up_executor_mapper& get_executor_mapper() = 0;

  /// \brief Returns the PCAP executors of this O-RAN CU-UP application unit.
  ///
  /// The executor mappers must be created with create_executor_mappers() before calling this method.
  /// It must not be called after create_o_cu_up_unit(), which transfers the mappers to the worker manager.
  virtual cu_up_pcap_executor_mapper& get_pcap_executors() = 0;
};

/// Creates an O-RAN CU-UP application unit.
std::unique_ptr<o_cu_up_application_unit> create_o_cu_up_application_unit(std::string_view app_name);

} // namespace ocudu
