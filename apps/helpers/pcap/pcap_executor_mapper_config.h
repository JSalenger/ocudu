// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

namespace ocudu {

/// PCAP executor mapper configuration.
struct pcap_executor_mapper_config {
  bool is_f1ap_enabled = false;
  bool is_ngap_enabled = false;
  bool is_e1ap_enabled = false;
  bool is_xnap_enabled = false;
  bool is_e2ap_enabled = false;
  bool is_ngu_enabled  = false;
  bool is_f1u_enabled  = false;
  bool is_xnu_enabled  = false;
  bool is_mac_enabled  = false;
  bool is_rlc_enabled  = false;
};

} // namespace ocudu
