# vcpkg triplet for native Termux (aarch64, bionic): the phone's LLVM
# (termux-toolchain.cmake), as a native build. vcpkg's arm64-android triplet wants the Android NDK, which
# has no aarch64 host build.
set(VCPKG_TARGET_ARCHITECTURE arm64)
set(VCPKG_CRT_LINKAGE dynamic)
set(VCPKG_LIBRARY_LINKAGE static)
set(VCPKG_CMAKE_SYSTEM_NAME Linux)
set(VCPKG_CHAINLOAD_TOOLCHAIN_FILE "${CMAKE_CURRENT_LIST_DIR}/termux-toolchain.cmake")
# vcpkg's RPATH fixup otherwise keeps only $ORIGIN paths, dropping the
# $PREFIX/lib that Termux's clang adds: the tools it builds then load Android's
# older /system_ext/lib64/libc++_shared.so and fail on missing symbols.
set(X_VCPKG_RPATH_KEEP_SYSTEM_PATHS ON)
# libgit2 takes qsort_r from the API 36 headers (it checks the prototype, not
# the libc), but termux-docker's libc is older and has none: the cloud's link
# failed (undefined symbol: qsort_r in git__qsort_r, maestro.yml, 2026-12-05).
# Its own sort instead, here and on the phone.
if(PORT STREQUAL "libgit2")
  list(APPEND VCPKG_CMAKE_CONFIGURE_OPTIONS -DGIT_QSORT_GNU=OFF
       -DGIT_QSORT_BSD=OFF)
endif()
