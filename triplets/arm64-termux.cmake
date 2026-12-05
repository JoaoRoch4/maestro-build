# vcpkg triplet for native Termux (aarch64, bionic): Termux's own clang, as a
# native build. vcpkg's arm64-android triplet wants the Android NDK, which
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
