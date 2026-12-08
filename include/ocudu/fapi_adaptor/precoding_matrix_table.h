// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/adt/complex.h"
#include "ocudu/adt/span.h"
#include "ocudu/ran/precoding/precoding_weight_matrix.h"
#include "ocudu/support/ocudu_assert.h"
#include <optional>
#include <vector>

namespace ocudu {
namespace fapi_adaptor {

/// \brief Read-only view of a precoding matrix table entry, as per SCF-222 v10.0 section 3.3.7, in table Precoding
/// matrix (PM) PDU.
///
/// The entry is a precoding matrix of \f$P \times L\f$ coefficients, with \f$P\f$ logical antenna ports at the
/// precoder output and \f$L\f$ layers. The coefficients are contiguous per layer: the coefficient of port \f$p\f$ and
/// layer \f$l\f$ is at position \f$p + l P\f$.
class precoding_matrix_table_entry
{
public:
  /// Creates an entry view over the given layer-contiguous coefficients.
  precoding_matrix_table_entry(span<const cf_t> weights_, unsigned nof_layers_, unsigned nof_ports_) :
    weights(weights_), nof_layers(nof_layers_), nof_ports(nof_ports_)
  {
  }

  /// Returns the number of layers, i.e. \c numLayers.
  unsigned get_nof_layers() const { return nof_layers; }

  /// Returns the number of logical antenna ports, i.e. \c numAntPorts.
  unsigned get_nof_ports() const { return nof_ports; }

  /// Returns all the coefficients, contiguous per layer.
  span<const cf_t> get_weights() const { return weights; }

  /// \brief Returns the coefficients of the given layer, one per port.
  /// \remark An assertion is triggered if the layer index is not lower than the number of layers.
  span<const cf_t> get_layer_weights(unsigned i_layer) const
  {
    ocudu_assert(
        i_layer < nof_layers, "The layer index {} must be lower than the number of layers {}.", i_layer, nof_layers);
    return weights.subspan(i_layer * nof_ports, nof_ports);
  }

private:
  /// View of the coefficients, owned by the precoding matrix table that created the entry.
  span<const cf_t> weights;
  unsigned         nof_layers;
  unsigned         nof_ports;
};

/// \brief FAPI precoding matrix (PM) table, as per SCF-222 v10.0 section 2.2.7.1.
///
/// The PM identifier of an entry is the precoding matrix index that the precoding codebook mapper returns. The
/// coefficients of all the entries are stored in a single buffer, contiguous per layer within each entry.
class precoding_matrix_table
{
public:
  /// \brief Adds the given precoding matrix with the given PM identifier.
  ///
  /// The coefficients are rearranged from the port-contiguous layout of the precoding weight matrix into the
  /// layer-contiguous layout of the table.
  /// \remark An assertion is triggered if an entry already exists for the given PM identifier.
  void add(unsigned pm_id, const precoding_weight_matrix& matrix);

  /// Returns true if an entry exists for the given PM identifier.
  bool contains(unsigned pm_id) const { return (pm_id < entries.size()) && entries[pm_id].has_value(); }

  /// \brief Returns the entry of the given PM identifier.
  /// \remark An assertion is triggered if no entry exists for the given PM identifier.
  precoding_matrix_table_entry get_entry(unsigned pm_id) const;

  /// Returns the number of PM identifiers that the table spans, including those with no entry.
  unsigned size() const { return entries.size(); }

private:
  /// Location and dimensions of an entry in the coefficient buffer.
  struct entry_descriptor {
    unsigned offset;
    unsigned nof_layers;
    unsigned nof_ports;
  };

  /// Entries indexed by PM identifier, empty for the identifiers with no entry.
  std::vector<std::optional<entry_descriptor>> entries;
  std::vector<cf_t>                            weights;
};

/// \brief Converts a precoding matrix table entry into a precoding weight matrix.
///
/// It rearranges the layer-contiguous coefficients of the entry into the port-contiguous layout of the matrix.
precoding_weight_matrix to_precoding_weight_matrix(const precoding_matrix_table_entry& entry);

} // namespace fapi_adaptor
} // namespace ocudu
