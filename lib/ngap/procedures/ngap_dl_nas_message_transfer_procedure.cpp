// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "ngap_dl_nas_message_transfer_procedure.h"
#include "ngap_asn1_converters.h"
#include "ocudu/asn1/ngap/common.h"
#include "ocudu/ngap/ngap_message.h"

using namespace ocudu;
using namespace ocudu::ocucp;
using namespace asn1::ngap;

ngap_dl_nas_message_transfer_procedure::ngap_dl_nas_message_transfer_procedure(
    const ngap_dl_nas_transport_message&         msg_,
    const ngap_ue_ids&                           ue_ids_,
    ngap_rrc_ue_notifier&                        rrc_ue_notifier_,
    ngap_ue_radio_capability_management_handler& ngap_handler_,
    ngap_message_notifier&                       amf_notifier_,
    ngap_ue_logger&                              logger_) :
  msg(msg_),
  ue_ids(ue_ids_),
  rrc_ue_notifier(rrc_ue_notifier_),
  ngap_handler(ngap_handler_),
  amf_notifier(amf_notifier_),
  logger(logger_)
{
}

void ngap_dl_nas_message_transfer_procedure::operator()(coro_context<async_task<void>>& ctx)
{
  CORO_BEGIN(ctx);

  logger.log_info("\"{}\" started...", name());

  send_pdu_to_rrc_ue();

  if (msg.ue_cap_info_request) {
    // Trigger UE Radio Capability Info Indication
    logger.log_info("UE Radio Capability Information requested");
    send_ue_radio_capability_info_indication();
  }

  logger.log_info("\"{}\" finished successfully", name());

  CORO_RETURN();
}

void ngap_dl_nas_message_transfer_procedure::send_pdu_to_rrc_ue()
{
  byte_buffer nas_pdu_copy = msg.nas_pdu.copy();
  if (not rrc_ue_notifier.on_new_pdu(std::move(msg.nas_pdu))) {
    logger.log_warning("NAS PDU could not be delivered to the UE");
    send_nas_non_delivery_indication(nas_pdu_copy);
  }
}

void ngap_dl_nas_message_transfer_procedure::send_nas_non_delivery_indication(const byte_buffer& nas_pdu)
{
  if (ue_ids.amf_ue_id == amf_ue_id_t::invalid) {
    logger.log_warning("Cannot send NASNonDeliveryIndication. Cause: AMF UE NGAP ID is not known");
    return;
  }

  ngap_message ngap_msg = {};
  ngap_msg.pdu.set_init_msg();
  ngap_msg.pdu.init_msg().load_info_obj(ASN1_NGAP_ID_NAS_NON_DELIVERY_IND);
  auto& ind           = ngap_msg.pdu.init_msg().value.nas_non_delivery_ind();
  ind->amf_ue_ngap_id = to_underlying(ue_ids.amf_ue_id);
  ind->ran_ue_ngap_id = to_underlying(ue_ids.ran_ue_id);
  ind->nas_pdu        = nas_pdu.copy();
  ind->cause          = cause_to_asn1(ngap_cause_radio_network_t::radio_conn_with_ue_lost);

  if (!amf_notifier.on_new_message(ngap_msg)) {
    logger.log_warning("Cannot send NASNonDeliveryIndication");
    return;
  }
  logger.log_info("Sent NASNonDeliveryIndication");
}

void ngap_dl_nas_message_transfer_procedure::send_ue_radio_capability_info_indication()
{
  ngap_ue_radio_capability_info_indication ue_radio_cap_info_indication;
  ue_radio_cap_info_indication.ue_index                  = msg.ue_index;
  ue_radio_cap_info_indication.ue_cap_rat_container_list = rrc_ue_notifier.on_ue_radio_access_cap_info_required();
  // Only transmit UE Radio Capability Info Indication if UE Capabilities are available
  if (!ue_radio_cap_info_indication.ue_cap_rat_container_list.empty()) {
    ngap_handler.handle_tx_ue_radio_capability_info_indication_required(ue_radio_cap_info_indication);
  }
}
