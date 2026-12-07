# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI
# Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.


add_executable(ldpc_chain_test ldpc_chain_test.cpp)
target_link_libraries(ldpc_chain_test ocudu_channel_coding ocudulog GTest::gtest GTest::gtest_main)
add_test(ldpc_chain_test ldpc_chain_test)

add_executable(ldpc_rate_dematcher_test ldpc_rate_dematcher_test.cpp)
target_link_libraries(ldpc_rate_dematcher_test ocudu_channel_coding ocudulog GTest::gtest GTest::gtest_main)
add_test(ldpc_rate_dematcher_test ldpc_rate_dematcher_test)

add_executable(ldpc_encoder_buffer_test ldpc_encoder_buffer_test.cpp)
target_link_libraries(ldpc_encoder_buffer_test ocudu_channel_coding ocudulog GTest::gtest GTest::gtest_main)
add_test(ldpc_encoder_buffer_test ldpc_encoder_buffer_test)

add_executable(ldpc_rate_matcher_packed_test ldpc_rate_matcher_packed_test.cpp)
target_link_libraries(ldpc_rate_matcher_packed_test ocudu_channel_coding ocudulog GTest::gtest GTest::gtest_main)
target_include_directories(ldpc_rate_matcher_packed_test PRIVATE ${CMAKE_SOURCE_DIR}/lib/phy/upper/channel_coding/ldpc
                                                                  ${CMAKE_SOURCE_DIR}/tests/test_doubles/utils)
add_test(ldpc_rate_matcher_packed_test ldpc_rate_matcher_packed_test)
