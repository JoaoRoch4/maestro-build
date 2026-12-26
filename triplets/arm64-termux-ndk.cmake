# vcpkg triplet for Termux's maestro built away from the phone, by the Android
# NDK (the cloud's maestro-termux.yml; the user, 2026-12-25: "Termina o
# worflow do maestrro", and of the choices "Maestro do Termux na nuvem"). The
# phone's own build is arm64-termux, which this one leaves as it is.
#
# As vcpkg's arm64-android, at the phone's API level, and everything static,
# the C++ library too: the executable needs nothing of Termux's packages.
set(VCPKG_TARGET_ARCHITECTURE arm64)
set(VCPKG_CRT_LINKAGE static)
set(VCPKG_LIBRARY_LINKAGE static)
set(VCPKG_CMAKE_SYSTEM_NAME Android)
set(VCPKG_CMAKE_SYSTEM_VERSION 36)
set(VCPKG_MAKE_BUILD_TRIPLET "--host=aarch64-linux-android")
set(VCPKG_CMAKE_CONFIGURE_OPTIONS -DANDROID_ABI=arm64-v8a)
set(VCPKG_BUILD_TYPE release)
# libgit2's package keeps what it linked: with the whole path vcpkg's
# find_library gives, it names this machine's NDK, and its shared libdl, which
# the tests' static executables can't take.
if(PORT STREQUAL "libgit2")
  # The search is the one pkg-config makes for libssh2's own libraries.
  list(APPEND VCPKG_CMAKE_CONFIGURE_OPTIONS -Dpkgcfg_lib_LIBSSH2_dl:STRING=dl)
endif()
