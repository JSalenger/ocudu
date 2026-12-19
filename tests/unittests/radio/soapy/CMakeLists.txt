# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

add_executable(radio_soapy_test radio_soapy_test.cpp)
target_include_directories(radio_soapy_test PRIVATE ${CMAKE_SOURCE_DIR}/lib/radio/soapy ${SOAPYSDR_INCLUDE_DIRS})
target_link_libraries(radio_soapy_test ocudu_radio ocudu_support ${SOAPYSDR_LIBRARIES} GTest::gtest GTest::gtest_main)
add_test(radio_soapy_test radio_soapy_test)
