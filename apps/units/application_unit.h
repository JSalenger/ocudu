// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

namespace YAML {
class Node;
}

namespace CLI {
class App;
} // namespace CLI

namespace ocudu {

class executor_metrics_channel_registry;
class timer_manager;
class worker_manager;
struct worker_manager_config;

/// Dependencies to create the executor mappers of an application unit.
struct executor_mapper_dependencies {
  /// Workers on top of which the executor mappers are built.
  worker_manager& workers;
  /// Application timers.
  timer_manager& timers;
  /// Executor metrics channel registry, or nullptr if the executor metrics are disabled.
  executor_metrics_channel_registry* exec_metrics_channel_registry = nullptr;
};

/// \brief Application unit interface.
///
/// An application unit object is the most basic building block used by an application. Possible implementations of this
/// object can be a CU or DU. The application must register the unit capabilities in the given services, so it can use
/// them. An application is composed of one or more units.
class application_unit
{
public:
  virtual ~application_unit() = default;

  /// Registers the parsing configuration properties that will be used by this application unit.
  virtual void on_parsing_configuration_registration(CLI::App& app) = 0;

  /// Auto derive configuration parameters.
  virtual void on_configuration_parameters_autoderivation(CLI::App& app) = 0;

  /// Registers the loggers of this application unit.
  virtual void on_loggers_registration() = 0;

  /// Returns true if the metrics are enabled for this application unit, otherwise false.
  virtual bool are_metrics_enabled() const = 0;

  /// Dumps the application unit configuration into the given YAML node.
  virtual void dump_config(YAML::Node& node) const = 0;

  /// \brief Fills the given worker manager configuration with the application unit worker requirements.
  ///
  /// The main pool configuration is already filled on entry. Units add to the requirements and never overwrite them,
  /// since several units share the same configuration.
  virtual void fill_worker_manager_config(worker_manager_config& config) = 0;

  /// \brief Creates the executor mappers of the application unit.
  ///
  /// The executors of the worker requirements filled in fill_worker_manager_config() exist on entry.
  virtual void create_executor_mappers(const executor_mapper_dependencies& dependencies) = 0;
};

} // namespace ocudu
