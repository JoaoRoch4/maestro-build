# SPDX-License-Identifier: BSD-3-Clause
#
# The compilers of the triplet x64-linux-libcxx21 (the preset ci's), as the
# phone's arm64-termux has Termux's clang (its ~/vcpkg-triplets'
# termux-toolchain.cmake): clang 21 for vcpkg's libraries, on libc++ 21
# (libcxx21.cmake). In place of vcpkg's linux.cmake, whose part a native x64
# build needs is here.
set(CMAKE_C_COMPILER clang-21)
set(CMAKE_CXX_COMPILER clang++-21)
# CMAKE_SYSTEM_NAME, set by the triplet, makes CMake take the build for a
# cross build and leave CMAKE_SYSTEM_PROCESSOR empty (linux.cmake does this).
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(CMAKE_CROSSCOMPILING OFF CACHE BOOL "")
# Static libraries linked into maestro's executables (linux.cmake's -fPIC).
if(NOT _MAESTRO_LIBCXX21_PIC)
  set(_MAESTRO_LIBCXX21_PIC 1)
  string(APPEND CMAKE_C_FLAGS_INIT " -fPIC")
  string(APPEND CMAKE_CXX_FLAGS_INIT " -fPIC")
endif()
include("${CMAKE_CURRENT_LIST_DIR}/libcxx21.cmake")
