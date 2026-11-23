// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "ocudu/fapi/fapi_power_unit.h"
#include <gtest/gtest.h>

using namespace ocudu;
using namespace fapi;

/// Power value in normalized dB used by the tests.
static constexpr float test_power_dB = 12.5F;
/// Conversion factor from dBFS to dBm used by the tests.
static constexpr float test_dbfs_to_dbm = 5.5F;
/// Conversion factor from dB to dBFS used by the tests.
static constexpr float test_db_to_dbfs = -3.25F;

/// Returns a FAPI power unit with the given value and the test conversion factors.
static fapi_power_unit make_power(float value_dB)
{
  return fapi_power_unit(value_dB, test_dbfs_to_dbm, test_db_to_dbfs);
}

TEST(fapi_power_unit_test, normalized_dB_returns_the_stored_value)
{
  fapi_power_unit power = make_power(test_power_dB);

  EXPECT_FLOAT_EQ(test_power_dB, power.to_normalized_dB());
  EXPECT_FLOAT_EQ(test_power_dB, power.value());
}

TEST(fapi_power_unit_test, dBFS_adds_the_dB_to_dBFS_conversion_factor)
{
  fapi_power_unit power = make_power(test_power_dB);

  EXPECT_FLOAT_EQ(test_power_dB + test_db_to_dbfs, power.to_dBFS());
}

TEST(fapi_power_unit_test, dBm_adds_both_conversion_factors)
{
  fapi_power_unit power = make_power(test_power_dB);

  EXPECT_FLOAT_EQ(test_power_dB + test_db_to_dbfs + test_dbfs_to_dbm, power.to_dBm());
}

TEST(fapi_power_unit_test, powers_with_the_same_value_and_factors_are_equal)
{
  fapi_power_unit power = make_power(test_power_dB);
  fapi_power_unit other = make_power(test_power_dB);

  EXPECT_TRUE(power == other);
  EXPECT_FALSE(power != other);
}

TEST(fapi_power_unit_test, powers_that_differ_in_the_value_or_a_factor_are_not_equal)
{
  static constexpr float other_value = 1.F;

  fapi_power_unit power             = make_power(test_power_dB);
  fapi_power_unit other_value_dB    = fapi_power_unit(other_value, test_dbfs_to_dbm, test_db_to_dbfs);
  fapi_power_unit other_dbfs_to_dbm = fapi_power_unit(test_power_dB, other_value, test_db_to_dbfs);
  fapi_power_unit other_db_to_dbfs  = fapi_power_unit(test_power_dB, test_dbfs_to_dbm, other_value);

  EXPECT_TRUE(power != other_value_dB);
  EXPECT_TRUE(power != other_dbfs_to_dbm);
  EXPECT_TRUE(power != other_db_to_dbfs);
  EXPECT_FALSE(power == other_value_dB);
  EXPECT_FALSE(power == other_dbfs_to_dbm);
  EXPECT_FALSE(power == other_db_to_dbfs);
}
