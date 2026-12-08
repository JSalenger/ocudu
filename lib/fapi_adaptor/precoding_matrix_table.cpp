// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "ocudu/fapi_adaptor/precoding_matrix_table.h"
#include "ocudu/adt/format.h"

using namespace ocudu;
using namespace fapi_adaptor;

void precoding_matrix_table::add(unsigned pm_id, const precoding_weight_matrix& matrix)
{
  ocudu_assert(!contains(pm_id), "The precoding matrix table already holds PM identifier {}.", pm_id);
  ocudu_assert(matrix.get_nof_layers() != 0, "The precoding matrix of PM identifier {} has no layers.", pm_id);

  if (pm_id >= entries.size()) {
    entries.resize(pm_id + 1);
  }

  unsigned nof_layers = matrix.get_nof_layers();
  unsigned nof_ports  = matrix.get_nof_ports();
  entries[pm_id]      = entry_descriptor{
           .offset = static_cast<unsigned>(weights.size()), .nof_layers = nof_layers, .nof_ports = nof_ports};

  for (unsigned i_layer = 0; i_layer != nof_layers; ++i_layer) {
    for (unsigned i_port = 0; i_port != nof_ports; ++i_port) {
      weights.push_back(matrix.get_coefficient(i_layer, i_port));
    }
  }
}

precoding_matrix_table_entry precoding_matrix_table::get_entry(unsigned pm_id) const
{
  ocudu_assert(contains(pm_id), "Invalid PM identifier {}, table size {}.", pm_id, entries.size());

  const entry_descriptor& entry = *entries[pm_id];
  return {span<const cf_t>(weights).subspan(entry.offset, entry.nof_layers * entry.nof_ports),
          entry.nof_layers,
          entry.nof_ports};
}

precoding_weight_matrix ocudu::fapi_adaptor::to_precoding_weight_matrix(const precoding_matrix_table_entry& entry)
{
  unsigned                nof_layers = entry.get_nof_layers();
  unsigned                nof_ports  = entry.get_nof_ports();
  precoding_weight_matrix matrix(nof_layers, nof_ports);

  for (unsigned i_layer = 0; i_layer != nof_layers; ++i_layer) {
    span<const cf_t> layer_weights = entry.get_layer_weights(i_layer);
    for (unsigned i_port = 0; i_port != nof_ports; ++i_port) {
      matrix.set_coefficient(layer_weights[i_port], i_layer, i_port);
    }
  }

  return matrix;
}
