// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "apps/helpers/executors/task_queue_sizes.h"
#include "pcap_executor_mapper.h"
#include "pcap_executor_mapper_config.h"
#include "ocudu/adt/mpmc_queue.h"
#include "ocudu/support/base_executor_mapper.h"
#include "ocudu/support/executors/strand_executor.h"

namespace ocudu {

/// PCAP executor mapper that creates one strand on the given pool executor for each enabled PCAP.
class pcap_executor_mapper_impl final : public base_executor_mapper,
                                        public du_pcap_executor_mapper,
                                        public cu_cp_pcap_executor_mapper,
                                        public cu_up_pcap_executor_mapper
{
public:
  ~pcap_executor_mapper_impl() override = default;

  pcap_executor_mapper_impl(const pcap_executor_mapper_config& config, task_executor& pool_task_exec)
  {
    // These layers have very low throughput, so no point in instantiating more than one strand.
    // This means that there is no parallelization in pcap writing across these layers.
    if (config.is_f1ap_enabled or config.is_ngap_enabled or config.is_xnap_enabled or config.is_e1ap_enabled or
        config.is_e2ap_enabled) {
      common_exec =
          make_task_strand_ptr<concurrent_queue_policy::lockfree_mpmc>(pool_task_exec, default_task_queue_size);
    }

    if (config.is_ngu_enabled) {
      ngu_exec = make_task_strand_ptr<concurrent_queue_policy::lockfree_mpmc>(pool_task_exec, default_task_queue_size);
    }
    if (config.is_f1u_enabled) {
      f1u_exec = make_task_strand_ptr<concurrent_queue_policy::lockfree_mpmc>(pool_task_exec, default_task_queue_size);
    }
    if (config.is_xnu_enabled) {
      xnu_exec = make_task_strand_ptr<concurrent_queue_policy::lockfree_mpmc>(pool_task_exec, default_task_queue_size);
    }
    if (config.is_mac_enabled) {
      mac_exec = make_task_strand_ptr<concurrent_queue_policy::lockfree_mpmc>(pool_task_exec, default_task_queue_size);
    }
    if (config.is_rlc_enabled) {
      rlc_exec = make_task_strand_ptr<concurrent_queue_policy::lockfree_mpmc>(pool_task_exec, default_task_queue_size);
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
