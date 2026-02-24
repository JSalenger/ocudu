/*
 *
 * Copyright 2021-2025 Software Radio Systems Limited
 *
 * By using this file, you agree to the terms and conditions set
 * forth in the LICENSE file which can be found at the top level of
 * the distribution.
 *
 */

#include <cstdint>
#include <vector>

#pragma once

// Each IIO sample packet will be headed by a known metadata header.
static constexpr unsigned    IIO_HEADER_LENGTH = 8;
static std::vector<uint32_t> IIO_HEADER_WORD = {0xbbbbaaaa, 0xddddcccc, 0xffffeeee, 0xabcddcba, 0xfedccdef, 0xdfcbaefd};
