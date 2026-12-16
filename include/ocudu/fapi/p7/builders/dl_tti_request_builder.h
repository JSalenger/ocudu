// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/fapi/p7/builders/dl_csi_rs_pdu_builder.h"
#include "ocudu/fapi/p7/builders/dl_pdcch_pdu_builder.h"
#include "ocudu/fapi/p7/builders/dl_pdsch_pdu_builder.h"
#include "ocudu/fapi/p7/builders/dl_prs_pdu_builder.h"
#include "ocudu/fapi/p7/builders/dl_ssb_pdu_builder.h"
#include "ocudu/fapi/p7/messages/dl_tti_request.h"

namespace ocudu {
namespace fapi {

/// DL_TTI.request message builder that helps to fill in the parameters specified in SCF-222 v4.0 section 3.4.2.
class dl_tti_request_builder
{
public:
  /// Constructs a builder that will help to fill the given DL TTI request message.
  explicit dl_tti_request_builder(dl_tti_request& msg_) : msg(msg_) {}

  /// \brief Sets the DL_TTI.request slot point and returns a reference to the builder.
  ///
  /// These parameters are specified in SCF-222 v4.0 section 3.4.2 in table DL_TTI.request message body.
  dl_tti_request_builder& set_slot(slot_point slot)
  {
    msg.slot = slot;

    return *this;
  }

  /// \brief Adds a PDCCH PDU to the message and returns a PDCCH PDU builder.
  ///
  /// These parameters are specified in SCF-222 v4.0 section 3.4.2.1 in table PDCCH PDU.
  dl_pdcch_pdu_builder add_pdcch_pdu() { return dl_pdcch_pdu_builder(msg.pdcch_pdus.emplace_back()); }

  /// \brief Adds a PDSCH PDU with the given RNTI to the message and returns a PDSCH PDU builder.
  ///
  /// These parameters are specified in SCF-222 v4.0 section 3.4.2.2 in table PDSCH PDU.
  dl_pdsch_pdu_builder add_pdsch_pdu(rnti_t rnti)
  {
    dl_pdsch_pdu_builder builder = add_pdsch_pdu();
    builder.set_ue_specific_parameters(rnti);

    return builder;
  }

  /// \brief Adds a PDSCH PDU to the message and returns a PDSCH PDU builder.
  ///
  /// These parameters are specified in SCF-222 v4.0 section 3.4.2.2 in table PDSCH PDU.
  dl_pdsch_pdu_builder add_pdsch_pdu() { return dl_pdsch_pdu_builder(msg.pdsch_pdus.emplace_back()); }

  /// \brief Adds a CSI-RS PDU to the message and returns a CSI-RS PDU builder.
  ///
  /// These parameters are specified in SCF-222 v4.0 section 3.4.2.3 in table CSI-RS PDU.
  dl_csi_rs_pdu_builder add_csi_rs_pdu() { return dl_csi_rs_pdu_builder(msg.csi_rs_pdus.emplace_back()); }

  /// \brief Adds an SSB PDU to the message and returns an SSB PDU builder.
  ///
  /// These parameters are specified in SCF-222 v4.0 section 3.4.2.4 in table SSB/PBCH PDU.
  dl_ssb_pdu_builder add_ssb_pdu() { return dl_ssb_pdu_builder(msg.ssb_pdus.emplace_back()); }

  /// \brief Adds a PRS PDU to the message and returns a PRS PDU builder.
  ///
  /// These parameters are specified in SCF-222 v8.0 section 3.4.2.4a in table PRS PDU.
  dl_prs_pdu_builder add_prs_pdu() { return dl_prs_pdu_builder(msg.prs_pdus.emplace_back()); }

private:
  dl_tti_request& msg;
};

} // namespace fapi
} // namespace ocudu
