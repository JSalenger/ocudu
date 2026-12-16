// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/adt/strong_type.h"
#include "fmt/base.h"

namespace ocudu {
namespace fapi {

namespace detail {
/// Tag struct used to uniquely identify the fapi_power units type.
struct fapi_power_tag {
  /// Text representation for the units.
  static const char* str() { return "dBphy"; }
};

} // namespace detail

/// \brief FAPI power measurement unit.
///
/// Stores a power value as a floating-point number in normalized dBs allowing to convert it to dBFS and dBm.
///
/// It has no arithmetic operators: the value is an absolute power level, so adding, scaling or incrementing it has no
/// physical meaning, and the result would lose the conversion factors.
class fapi_power_unit : public strong_type<float, detail::fapi_power_tag>
{
public:
  /// Creates a FAPI power unit with a normalized dB.
  ///
  /// \param[in] value_dB Value in normalized dB.
  /// \param[in] dbfs_to_dbm_conversion_factor_ Value in dBm at the antenna connector equivalent to 0 dBFS, given the
  /// current radio gain.
  /// \param[in] db_to_dbfs_conversion_factor_ Value in dB relative to Full Scale (dBFS) equivalent to 0 dB in
  /// normalized units, i.e., as coming from the physical layer.
  /// \remark For split-8 configurations, changes to the radio \c rx_gain may require an update of the \c
  /// dbfs_to_dbm_conversion_factor_ value.
  constexpr fapi_power_unit(value_type value_dB,
                            float      dbfs_to_dbm_conversion_factor_,
                            float      db_to_dbfs_conversion_factor_) :
    strong_type(value_dB),
    dbfs_to_dbm_conversion_factor(dbfs_to_dbm_conversion_factor_),
    db_to_dbfs_conversion_factor(db_to_dbfs_conversion_factor_)
  {
  }

  /// Returns the stored value in normalized dB (raw floating-point representation).
  constexpr value_type to_normalized_dB() const { return this->value(); }

  /// Converts the stored normalized dB value to dBFS.
  constexpr value_type to_dBFS() const { return this->value() + db_to_dbfs_conversion_factor; }

  /// Converts the stored normalized dB value to dBm.
  constexpr value_type to_dBm() const { return to_dBFS() + dbfs_to_dbm_conversion_factor; }

  /// Two powers are equal when their normalized values and both conversion factors are equal.
  friend constexpr bool operator==(const fapi_power_unit& lhs, const fapi_power_unit& rhs)
  {
    return lhs.value() == rhs.value() && lhs.dbfs_to_dbm_conversion_factor == rhs.dbfs_to_dbm_conversion_factor &&
           lhs.db_to_dbfs_conversion_factor == rhs.db_to_dbfs_conversion_factor;
  }

  friend constexpr bool operator!=(const fapi_power_unit& lhs, const fapi_power_unit& rhs) { return !(lhs == rhs); }

private:
  float dbfs_to_dbm_conversion_factor;
  float db_to_dbfs_conversion_factor;
};

} // namespace fapi
} // namespace ocudu

namespace fmt {
template <>
struct formatter<ocudu::fapi::fapi_power_unit> {
  template <typename ParseContext>
  auto parse(ParseContext& ctx)
  {
    return ctx.begin();
  }

  template <typename FormatContext>
  auto format(const ocudu::fapi::fapi_power_unit& power, FormatContext& ctx) const
  {
    return format_to(ctx.out(), "{:.1f}dB", power.to_normalized_dB());
  }
};
} // namespace fmt
