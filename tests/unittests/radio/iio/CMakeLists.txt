# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI


add_executable(radio_iio_validator_test radio_iio_validator_test.cpp)
target_link_libraries(radio_iio_validator_test ocudu_radio ocudu_support ocudu::iio GTest::gtest GTest::gtest_main)
target_include_directories(radio_iio_validator_test PRIVATE ${CMAKE_SOURCE_DIR}/lib/radio/iio)
add_test(radio_iio_validator_test radio_iio_validator_test)

add_executable(iio_rx_block_parser_test iio_rx_block_parser_test.cpp)
target_link_libraries(iio_rx_block_parser_test ocudu_radio ocudu_support ocudu::iio GTest::gtest GTest::gtest_main)
target_include_directories(iio_rx_block_parser_test PRIVATE ${CMAKE_SOURCE_DIR}/lib/radio/iio)
add_test(iio_rx_block_parser_test iio_rx_block_parser_test)

add_executable(iio_tx_block_alignment_test iio_tx_block_alignment_test.cpp)
target_link_libraries(iio_tx_block_alignment_test GTest::gtest GTest::gtest_main)
target_include_directories(iio_tx_block_alignment_test PRIVATE ${CMAKE_SOURCE_DIR}/lib/radio/iio)
add_test(iio_tx_block_alignment_test iio_tx_block_alignment_test)

# libiio may live outside the default loader path; make it discoverable when running via ctest.
if (IIO_LIBRARY_DIRS)
    set_tests_properties(radio_iio_validator_test iio_rx_block_parser_test PROPERTIES
            ENVIRONMENT "LD_LIBRARY_PATH=${IIO_LIBRARY_DIRS}:$ENV{LD_LIBRARY_PATH}")
endif ()
