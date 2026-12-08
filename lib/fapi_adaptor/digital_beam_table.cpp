// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "ocudu/fapi_adaptor/digital_beam_table.h"
#include "ocudu/adt/format.h"
#include "ocudu/ran/beamforming/beam_identifier_helpers.h"
#include "ocudu/ran/beamforming/beam_weights_codebook.h"

using namespace ocudu;
using namespace fapi_adaptor;

digital_beam_table::digital_beam_table(const beam_weights_codebook& codebook) :
  nof_beams(codebook.get_nof_beams()), nof_antennas(codebook.get_nof_antennas()), weights(nof_beams * nof_antennas)
{
  for (unsigned i_beam = 0; i_beam != nof_beams; ++i_beam) {
    for (unsigned i_antenna = 0; i_antenna != nof_antennas; ++i_antenna) {
      weights[i_antenna + i_beam * nof_antennas] = codebook.get_coefficient(to_beam_id(i_beam), i_antenna);
    }
  }
}

span<const cf_t> digital_beam_table::get_weights(beam_identifier beam_id) const
{
  unsigned i_beam = to_underlying(beam_id);
  ocudu_assert(i_beam < nof_beams, "Beam identifier {} is out of range for a table of {} beams.", i_beam, nof_beams);

  return span<const cf_t>(weights).subspan(i_beam * nof_antennas, nof_antennas);
}
