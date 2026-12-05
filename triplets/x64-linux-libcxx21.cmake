# SPDX-License-Identifier: BSD-3-Clause
#
# vcpkg's libraries in the cloud (the preset ci) as the phone builds them
# (its ~/vcpkg-triplets' arm64-termux: Termux's clang 21, static, on Termux's
# libc++ 21): clang 21 from apt.llvm.org on libc++ 21
# (libcxx21-toolchain.cmake). The runner's libstdc++ can't link with
# maestro, which is built on libc++.
set(VCPKG_TARGET_ARCHITECTURE x64)
set(VCPKG_CRT_LINKAGE dynamic)
set(VCPKG_LIBRARY_LINKAGE static)
set(VCPKG_CMAKE_SYSTEM_NAME Linux)
set(VCPKG_CHAINLOAD_TOOLCHAIN_FILE
    "${CMAKE_CURRENT_LIST_DIR}/libcxx21-toolchain.cmake")
# The chainloaded file is in each library's ABI hash; the one it includes
# isn't, unless named here.
set(VCPKG_HASH_ADDITIONAL_FILES "${CMAKE_CURRENT_LIST_DIR}/libcxx21.cmake")
