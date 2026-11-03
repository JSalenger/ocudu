# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

    set(CMAKE_SYSTEM_NAME Linux )
    set(CMAKE_SYSTEM_PROCESSOR aarch64)
    set(CMAKE_CROSSCOMPILING TRUE)

    set(CMAKE_C_FLAGS $ENV{CFLAGS} CACHE STRING "" FORCE )
    set(CMAKE_CXX_FLAGS $ENV{CXXFLAGS}  CACHE STRING "" FORCE )
    set(CMAKE_ASM_FLAGS ${CMAKE_C_FLAGS} CACHE STRING "" FORCE )
    set(CMAKE_LDFLAGS_FLAGS ${CMAKE_CXX_FLAGS} CACHE STRING "" FORCE )

    # OCUDU's top-level CMakeLists.txt defaults MCPU=generic on aarch64.
    # Set it forcibly to the ZCU102 CPU.
    set(MCPU "cortex-a53" CACHE STRING "" FORCE)

    # PetaLinux's environment-setup script generates these flags in the $CXXFLAGS:
    #  -mcpu=cortex-a72.cortex-a53 -march=armv8-a+crc.
    #
    # With both -march and -mcpu present (set in $CXX/$CXXFLAGS and in OCUDU CMake variable),
    #  GCC takes ISA features from -march and drops the ones from -mcpu.
    #  Even if cmake is provided with correct -DMCPU=cortex-a53+crypto, the +crypto suffix is dropped,
    #  so PMULL intrinsics (vmull_p64) fail to inline in lib/phy/upper/channel_coding.
    #  The workaround is to add +crypto to the -march:
    add_compile_options(-march=armv8-a+crc+crypto)

    set(CMAKE_FIND_ROOT_PATH $ENV{SDKTARGETSYSROOT})
    set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
    set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
    set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
    set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

    set(CMAKE_CROSSCOMPILING_EMULATOR "$ENV{OECORE_NATIVE_SYSROOT}/usr/bin/qemu-aarch64;-L;$ENV{SDKTARGETSYSROOT}")
