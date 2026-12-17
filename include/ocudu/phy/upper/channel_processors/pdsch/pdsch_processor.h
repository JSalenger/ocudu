// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/adt/expected.h"
#include "ocudu/adt/static_vector.h"
#include "ocudu/phy/support/mask_types.h"
#include "ocudu/phy/support/rb_allocation.h"
#include "ocudu/phy/support/re_pattern.h"
#include "ocudu/phy/support/resource_grid_writer.h"
#include "ocudu/phy/upper/channel_processors/pdsch/pdsch_tx_parameters.h"
#include "ocudu/phy/upper/dmrs_mapping.h"
#include "ocudu/ran/dmrs/dmrs.h"
#include "ocudu/ran/pdsch/pdsch_context.h"
#include "ocudu/ran/precoding_beamforming_configuration.h"
#include "ocudu/ran/ptrs/ptrs.h"
#include "ocudu/ran/sch/ldpc_base_graph.h"
#include "ocudu/ran/sch/modulation_scheme.h"
#include "ocudu/ran/slot_point.h"
#include "ocudu/support/shared_transport_block.h"

namespace ocudu {

class resource_grid_writer;

class pdsch_processor_notifier
{
public:
  virtual ~pdsch_processor_notifier() = default;

  virtual void on_finish_processing() = 0;
};

/// Describes the PDSCH processor interface.
class pdsch_processor
{
public:
  /// Default destructor.
  virtual ~pdsch_processor() = default;

  /// \brief Processes a PDSCH transmission.
  /// \param[out] grid       Resource grid writer interface.
  /// \param[out] notifier   PDSCH processor notifier.
  /// \param[in]  data       The codewords to transmit.
  /// \param[in]  pdu        Necessary parameters to process the PDSCH transmission.
  /// \remark The number of transport blocks must be equal to the number of codewords in \c pdu.
  /// \remark The size of each transport block is determined by <tt> data[TB index].size() </tt>
  virtual void process(resource_grid_writer&                                           grid,
                       pdsch_processor_notifier&                                       notifier,
                       static_vector<shared_transport_block, MAX_NOF_TRANSPORT_BLOCKS> data,
                       pdsch_tx_parameters_ptr                                         pdu) = 0;
};

/// \brief Describes the PDSCH processor validator interface.
class pdsch_pdu_validator
{
public:
  /// Default destructor.
  virtual ~pdsch_pdu_validator() = default;

  /// \brief Validates PDSCH processor configuration parameters.
  /// \return A success if the parameters contained in \c pdu are supported, an error message otherwise.
  virtual error_type<std::string> is_valid(const pdsch_tx_parameters& pdu, unsigned cell_bandwidth_prbs) const = 0;
};

} // namespace ocudu
