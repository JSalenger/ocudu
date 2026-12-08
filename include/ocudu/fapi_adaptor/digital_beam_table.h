// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/adt/complex.h"
#include "ocudu/adt/span.h"
#include "ocudu/ran/beamforming/beam_identifier.h"
#include <vector>

namespace ocudu {

class beam_weights_codebook;

namespace fapi_adaptor {

/// \brief FAPI digital beam table (DBT), as per SCF-222 v10.0 section 2.2.7.1.
///
/// Associates each beam identifier with one weight per antenna. The weights of each beam are contiguous, so that a
/// beam is addressable as a single vector.
class digital_beam_table
{
public:
  /// Creates the table from the given beam weights codebook.
  explicit digital_beam_table(const beam_weights_codebook& codebook);

  /// Returns the number of beams.
  unsigned get_nof_beams() const { return nof_beams; }

  /// Returns the number of antennas, i.e. the number of weights per beam.
  unsigned get_nof_antennas() const { return nof_antennas; }

  /// \brief Returns the weights of the given beam, one per antenna.
  /// \remark An assertion is triggered if the beam identifier is out of range.
  span<const cf_t> get_weights(beam_identifier beam_id) const;

private:
  unsigned          nof_beams;
  unsigned          nof_antennas;
  std::vector<cf_t> weights;
};

} // namespace fapi_adaptor
} // namespace ocudu
