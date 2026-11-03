# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI


# Try to find libiio (Industrial I/O library, used by Pluto/AntSDR/MPSoC).
#
# Once done, this will define:
#  IIO_FOUND             - System has libiio
#  IIO_VERSION           - Full version string reported by pkg-config
#  IIO_HAS_V1_API        - TRUE when the detected library exposes the libiio v1.x API
#  ocudu::iio            - INTERFACE IMPORTED target carrying the correct include
#                          directory and link flags for the detected version. Downstream
#                          targets should `target_link_libraries(... PRIVATE ocudu::iio)`
#                          and `#include <iio.h>` regardless of the libiio version.
#
# Inputs:
#  IIO_MIN_VERSION       - Minimum version accepted
#  ENV{LIBIIO_DIR}       - Optional install prefix to search first

# This module requires PkgConfig
find_package(PkgConfig REQUIRED)

# Set search path
if (DEFINED ENV{LIBIIO_DIR})
    file(TO_CMAKE_PATH "$ENV{LIBIIO_DIR}" IIO_SEARCH_PATH)
    set(CMAKE_PREFIX_PATH "${IIO_SEARCH_PATH}")
endif (DEFINED ENV{LIBIIO_DIR})

unset(IIO_FOUND CACHE)
pkg_check_modules(IIO libiio>=${IIO_MIN_VERSION})

# The IIO_MIN_VERSION and REQUIRED checks are performed by find_package_handle_standard_args.
set(IIO_FIND_QUIETLY TRUE)
include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(IIO REQUIRED_VARS IIO_LDFLAGS VERSION_VAR IIO_VERSION)

if (IIO_FOUND)
    # In case LIBIIO_DIR was supplied, do a sanity-check that the library was not relocated after installation
    if (DEFINED ENV{LIBIIO_DIR} AND DEFINED IIO_PREFIX)
        if (NOT "${IIO_PREFIX}" STREQUAL "${IIO_SEARCH_PATH}")
            message(WARNING
                    "libiio prefix detected by pkg-config (${IIO_PREFIX}) does not match the requested "
                    "LIBIIO_DIR (${IIO_SEARCH_PATH}); the resulting library and headers may be incorrect. "
                    "Verify that the .pc file was not relocated from its original install directory.")
        endif ()
    endif ()

    set(IIO_LIBRARIES ${IIO_LDFLAGS})

    if (IIO_VERSION MATCHES "^1\\.[0-9]+")
        set(IIO_HAS_V1_API TRUE)
        set(IIO_API_LABEL "modern API")
    else ()
        set(IIO_HAS_V1_API FALSE)
        set(IIO_API_LABEL "legacy API")
    endif ()

    # Modern v1.x has iio.h under <install_prefix>/include/iio/.
    # Legacy v0.x has iio.h under <install_prefix>/include/.
    # Build an imported INTERFACE target so callers can stay version-agnostic and always write `#include <iio.h>`.
    set(iio_target_includes "")
    if (IIO_HAS_V1_API)
        foreach (iio_inc ${IIO_INCLUDE_DIRS})
            if (EXISTS "${iio_inc}/iio/iio.h")
                list(APPEND iio_target_includes "${iio_inc}/iio")
            endif ()
        endforeach ()
    else ()
        set(iio_target_includes ${IIO_INCLUDE_DIRS})
    endif ()

    # If the v1.x probe failed to locate iio/iio.h, fall back to the raw pkg-config "include dirs" with a warning
    if (IIO_HAS_V1_API AND NOT iio_target_includes)
        message(WARNING
                "modern libiio reported by pkg-config (version ${IIO_VERSION}) but iio/iio.h "
                "was not located under any of: ${IIO_INCLUDE_DIRS}. Falling back to the raw pkg-config include dirs.")
        set(iio_target_includes ${IIO_INCLUDE_DIRS})
    endif ()

    # Finally add the ocudu::iio target with correct link properties and include path.
    if (NOT TARGET ocudu::iio)
        add_library(ocudu::iio INTERFACE IMPORTED)
    endif ()
    set_target_properties(ocudu::iio PROPERTIES
                          INTERFACE_INCLUDE_DIRECTORIES "${iio_target_includes}"
                          INTERFACE_LINK_LIBRARIES      "${IIO_LDFLAGS}")

    message(STATUS "libiio version: ${IIO_VERSION} - ${IIO_API_LABEL}")
    message(STATUS "libiio LIBRARIES: ${IIO_LIBRARIES}")
    message(STATUS "libiio INCLUDE DIRS: ${iio_target_includes}")
endif (IIO_FOUND)

mark_as_advanced(IIO_LIBRARIES IIO_INCLUDE_DIRS IIO_VERSION IIO_HAS_V1_API IIO_API_LABEL)

