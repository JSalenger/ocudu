# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

set(SOURCES_IIO
        helpers/iio_helper_functions_common.cpp
        helpers/iio_mmap_register_block.cpp
        helpers/iio_rx_block_parser.cpp
        radio_config_iio_validator.cpp
        radio_factory_iio_impl.cpp
        radio_iio_device.cpp
        radio_iio_phy_device.cpp
        radio_session_iio_impl.cpp
        receiver/iio_rx_metrics_collector.cpp
        receiver/radio_iio_rx_stream_common_impl.cpp
        transmitter/iio_tx_metrics_collector.cpp
        transmitter/radio_iio_tx_stream_common_impl.cpp)

if (IIO_HAS_V1_API)
    list(APPEND SOURCES_IIO
            helpers/iio_helper_functions_v1.cpp
            receiver/radio_iio_rx_stream_v1_impl.cpp
            transmitter/radio_iio_tx_stream_v1_impl.cpp)
else ()
    list(APPEND SOURCES_IIO
            helpers/iio_helper_functions_legacy.cpp
            receiver/radio_iio_rx_stream_legacy_impl.cpp
            transmitter/radio_iio_tx_stream_legacy_impl.cpp)
endif ()

add_library(ocudu_radio_iio STATIC ${SOURCES_IIO})

if (IIO_HAS_V1_API)
    target_compile_definitions(ocudu_radio_iio PUBLIC OCUDU_IIO_HAS_V1_API)
endif ()

target_link_libraries(ocudu_radio_iio PRIVATE ocudu::iio fmt ocudulog ocudu_support)
add_to_exported_libs(ocudu_radio_iio)
