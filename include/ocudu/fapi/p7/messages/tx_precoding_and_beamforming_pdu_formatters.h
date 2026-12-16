// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/adt/format.h"
#include "ocudu/fapi/p7/messages/tx_precoding_and_beamforming_pdu.h"
#include "ocudu/ran/beamforming/beam_identifier_formatters.h"

namespace fmt {

/// Custom formatter for \c ocudu::fapi::tx_precoding_and_beamforming_pdu.
template <>
struct formatter<ocudu::fapi::tx_precoding_and_beamforming_pdu> {
  template <typename ParseContext>
  auto parse(ParseContext& ctx)
  {
    return ctx.begin();
  }

  template <typename FormatContext>
  auto format(const ocudu::fapi::tx_precoding_and_beamforming_pdu& pdu, FormatContext& ctx) const
  {
    if (std::holds_alternative<std::monostate>(pdu.scheme)) {
      return format_to(ctx.out(), "precoding_and_beamforming=none");
    }

    if (const auto* dynamic =
            std::get_if<ocudu::fapi::tx_precoding_and_beamforming_pdu::dynamic_precoding>(&pdu.scheme)) {
      return format_to(ctx.out(),
                       "precoding_and_beamforming.prg_size={} precoding_and_beamforming.weights={}x{}",
                       dynamic->prg_size,
                       dynamic->weights.get_nof_layers(),
                       dynamic->weights.get_nof_ports());
    }

    const auto& semi_static =
        std::get<ocudu::fapi::tx_precoding_and_beamforming_pdu::semi_static_precoding>(pdu.scheme);
    format_to(
        ctx.out(), "precoding_and_beamforming.pmrg_size={} precoding_and_beamforming.pm_index=", semi_static.pmrg_size);
    if (semi_static.pmrgs.empty()) {
      format_to(ctx.out(), "na");
    } else {
      format_to(ctx.out(), "{{{}}}", fmt::join(semi_static.pmrgs, ", "));
    }

    format_to(
        ctx.out(), " precoding_and_beamforming.bfg_size={} precoding_and_beamforming.beams=", semi_static.bfg_size);
    if (semi_static.bfgs.empty()) {
      return format_to(ctx.out(), "na");
    }

    format_to(ctx.out(), "{{");
    for (unsigned i_bfg = 0, nof_bfgs = semi_static.bfgs.size(); i_bfg != nof_bfgs; ++i_bfg) {
      format_to(ctx.out(), "{}[{}]", (i_bfg == 0) ? "" : ", ", fmt::join(semi_static.bfgs[i_bfg], ", "));
    }
    return format_to(ctx.out(), "}}");
  }
};

} // namespace fmt
