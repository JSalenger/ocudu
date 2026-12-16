// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/fapi/p7/builders/uci_pucch_pdu_format_0_1_builder.h"
#include "ocudu/fapi/p7/builders/uci_pucch_pdu_format_2_3_4_builder.h"
#include "ocudu/fapi/p7/builders/uci_pusch_pdu_builder.h"
#include "ocudu/fapi/p7/messages/uci_indication.h"

namespace ocudu {
namespace fapi {

/// UCI.indication message builder that helps to fill in the parameters specified in SCF-222 v4.0 section 3.4.9.
class uci_indication_builder
{
  uci_indication& msg;

public:
  explicit uci_indication_builder(uci_indication& msg_) : msg(msg_) {}

  /// \brief Sets the \e UCI.indication slot point and returns a reference to the builder.
  ///
  /// These parameters are specified in SCF-222 v4.0 section 3.4.9 in table UCI.indication message body.
  uci_indication_builder& set_slot(slot_point slot)
  {
    msg.slot = slot;

    return *this;
  }

  /// \brief Selects a PUSCH PDU as the PDU of the \e UCI.indication message and returns a PUSCH PDU builder.
  ///
  /// These parameters are specified in SCF-222 v4.0 section 3.4.9 in table UCI.indication message body.
  /// \remark An assertion is triggered if a PDU was already selected for this message.
  uci_pusch_pdu_builder select_pusch_pdu()
  {
    assert_no_pdu_selected();
    return uci_pusch_pdu_builder(msg.pdu.emplace<uci_pusch_pdu>());
  }

  /// \brief Selects a PUCCH Format 0 or Format 1 PDU as the PDU of the \e UCI.indication message and returns a PUCCH
  /// Format 0 and Format 1 PDU builder.
  ///
  /// These parameters are specified in SCF-222 v4.0 section 3.4.9 in table UCI.indication message body.
  /// \remark An assertion is triggered if a PDU was already selected for this message.
  uci_pucch_pdu_format_0_1_builder select_pucch_pdu_format_0_1()
  {
    assert_no_pdu_selected();
    return uci_pucch_pdu_format_0_1_builder(msg.pdu.emplace<uci_pucch_pdu_format_0_1>());
  }

  /// \brief Selects a PUCCH Format 2, Format 3 or Format 4 PDU as the PDU of the \e UCI.indication message and returns
  /// a PUCCH Format 2, Format 3 and Format 4 PDU builder.
  ///
  /// These parameters are specified in SCF-222 v4.0 section 3.4.9 in table UCI.indication message body.
  /// \remark An assertion is triggered if a PDU was already selected for this message.
  uci_pucch_pdu_format_2_3_4_builder select_pucch_pdu_format_2_3_4()
  {
    assert_no_pdu_selected();
    return uci_pucch_pdu_format_2_3_4_builder(msg.pdu.emplace<uci_pucch_pdu_format_2_3_4>());
  }

private:
  /// Checks that no PDU was selected yet for the message.
  void assert_no_pdu_selected() const
  {
    ocudu_assert(std::holds_alternative<std::monostate>(msg.pdu),
                 "UCI.indication PDU already selected, variant index {}",
                 msg.pdu.index());
  }
};

} // namespace fapi
} // namespace ocudu
