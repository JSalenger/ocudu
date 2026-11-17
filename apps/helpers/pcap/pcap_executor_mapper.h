// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "apps/helpers/executors/task_queue_sizes.h"
#include "ocudu/adt/mpmc_queue.h"
#include "ocudu/support/executors/strand_executor.h"
#include "ocudu/support/executors/task_executor.h"
#include <memory>

namespace ocudu {

/// Mapper of PCAP executors for the DU.
class du_pcap_executor_mapper
{
public:
  virtual ~du_pcap_executor_mapper() = default;

  /// Retrieves the executor for F1AP PCAP writing.
  virtual task_executor& get_f1ap_executor() = 0;

  /// Retrieves the executor for E2AP PCAP writing.
  virtual task_executor& get_e2ap_executor() = 0;

  /// Retrieves the executor for F1U PCAP writing.
  virtual task_executor& get_f1u_executor() = 0;

  /// Retrieves the executor for MAC PCAP writing.
  virtual task_executor& get_mac_executor() = 0;

  /// Retrieves the executor for RLC PCAP writing.
  virtual task_executor& get_rlc_executor() = 0;
};

/// Mapper of PCAP executors for the CU-CP.
class cu_cp_pcap_executor_mapper
{
public:
  virtual ~cu_cp_pcap_executor_mapper() = default;

  /// Retrieves the executor for F1AP PCAP writing.
  virtual task_executor& get_f1ap_executor() = 0;

  /// Retrieves the executor for NGAP PCAP writing.
  virtual task_executor& get_ngap_executor() = 0;

  /// Retrieves the executor for XNAP PCAP writing.
  virtual task_executor& get_xnap_executor() = 0;

  /// Retrieves the executor for E2AP PCAP writing.
  virtual task_executor& get_e2ap_executor() = 0;

  /// Retrieves the executor for E1AP PCAP writing.
  virtual task_executor& get_e1ap_executor() = 0;
};

/// Mapper of PCAP executors for the CU-UP.
class cu_up_pcap_executor_mapper
{
public:
  virtual ~cu_up_pcap_executor_mapper() = default;

  /// Retrieves the executor for E2AP PCAP writing.
  virtual task_executor& get_e2ap_executor() = 0;

  /// Retrieves the executor for F1U PCAP writing.
  virtual task_executor& get_f1u_executor() = 0;

  /// Retrieves the executor for Xn-U PCAP writing.
  virtual task_executor& get_xnu_executor() = 0;

  /// Retrieves the executor for E1AP PCAP writing.
  virtual task_executor& get_e1ap_executor() = 0;

  /// Retrieves the executor for NG-U PCAP writing.
  virtual task_executor& get_ngu_executor() = 0;
};

/// PCAPs that need an executor.
struct pcap_executor_mapper_config {
  /// Low throughput PCAPs (F1AP, NGAP, XnAP, E1AP and E2AP). They share one strand.
  bool is_common_enabled = false;
  bool is_ngu_enabled    = false;
  bool is_f1u_enabled    = false;
  bool is_xnu_enabled    = false;
  bool is_mac_enabled    = false;
  bool is_rlc_enabled    = false;
};

/// PCAP executor mapper that creates one strand on the given pool executor for each enabled PCAP.
class pcap_executor_mapper_impl final : public du_pcap_executor_mapper,
                                        public cu_cp_pcap_executor_mapper,
                                        public cu_up_pcap_executor_mapper
{
public:
  pcap_executor_mapper_impl(const pcap_executor_mapper_config& config, task_executor& pool_exec)
  {
    // These layers have very low throughput, so no point in instantiating more than one strand.
    // This means that there is no parallelization in pcap writing across these layers.
    if (config.is_common_enabled) {
      common_exec = make_task_strand_ptr<concurrent_queue_policy::lockfree_mpmc>(pool_exec, default_task_queue_size);
    }
    if (config.is_ngu_enabled) {
      ngu_exec = make_task_strand_ptr<concurrent_queue_policy::lockfree_mpmc>(pool_exec, default_task_queue_size);
    }
    if (config.is_f1u_enabled) {
      f1u_exec = make_task_strand_ptr<concurrent_queue_policy::lockfree_mpmc>(pool_exec, default_task_queue_size);
    }
    if (config.is_xnu_enabled) {
      xnu_exec = make_task_strand_ptr<concurrent_queue_policy::lockfree_mpmc>(pool_exec, default_task_queue_size);
    }
    if (config.is_mac_enabled) {
      mac_exec = make_task_strand_ptr<concurrent_queue_policy::lockfree_mpmc>(pool_exec, default_task_queue_size);
    }
    if (config.is_rlc_enabled) {
      rlc_exec = make_task_strand_ptr<concurrent_queue_policy::lockfree_mpmc>(pool_exec, default_task_queue_size);
    }
  }

  task_executor& get_f1ap_executor() override { return *common_exec; }
  task_executor& get_ngap_executor() override { return *common_exec; }
  task_executor& get_xnap_executor() override { return *common_exec; }
  task_executor& get_e1ap_executor() override { return *common_exec; }
  task_executor& get_e2ap_executor() override { return *common_exec; }
  task_executor& get_ngu_executor() override { return *ngu_exec; }
  task_executor& get_f1u_executor() override { return *f1u_exec; }
  task_executor& get_xnu_executor() override { return *xnu_exec; }
  task_executor& get_mac_executor() override { return *mac_exec; }
  task_executor& get_rlc_executor() override { return *rlc_exec; }

private:
  std::unique_ptr<task_executor> common_exec;
  std::unique_ptr<task_executor> ngu_exec;
  std::unique_ptr<task_executor> f1u_exec;
  std::unique_ptr<task_executor> xnu_exec;
  std::unique_ptr<task_executor> mac_exec;
  std::unique_ptr<task_executor> rlc_exec;
};

} // namespace ocudu
