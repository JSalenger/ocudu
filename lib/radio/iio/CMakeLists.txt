#
# Copyright 2021-2025 Software Radio Systems Limited
#
# By using this file, you agree to the terms and conditions set
# forth in the LICENSE file which can be found at the top level of
# the distribution.
#

# Add the RF IIO library.
if (IIO_LEGACY)
  add_definitions(-DIIO_LEGACY)
endif (IIO_LEGACY)
set(SOURCES_IIO
  radio_factory_iio_impl.cpp
  radio_session_iio_impl.cpp
  radio_iio_device.cpp
  radio_iio_rx_stream.cpp
  radio_iio_tx_stream.cpp
  iio_helper_functions.cpp
  radio_config_iio_validator.cpp
)
add_library(ocudu_radio_iio SHARED ${SOURCES_IIO})
target_link_libraries(ocudu_radio_iio ${IIO_LIBRARIES} fmt ocudulog ocudu_support)

add_to_exported_libs(ocudu_radio_iio)

