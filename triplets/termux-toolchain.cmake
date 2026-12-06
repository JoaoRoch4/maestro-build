# The compilers for vcpkg's arm64-termux triplet: the phone's LLVM 23
# (~/llvm-23, JoaoRoch4/termux-llvm; the user, 2026-12-05: "agora passa o
# termux pro 23 tbm", "nao esquece do vcpkg"), the presets' and the NDK's.
# Elsewhere (the cloud's termux-docker has no ~/llvm-23) Termux's own clang.
# A full path, as vcpkg's builds may not see $HOME; CMake then finds llvm-ar
# and llvm-ranlib beside it. Another compiler changes every port's ABI hash.
set(_termux_llvm "/data/data/com.termux/files/home/llvm-23/bin")
if(EXISTS "${_termux_llvm}/clang++")
  set(CMAKE_C_COMPILER "${_termux_llvm}/clang")
  set(CMAKE_CXX_COMPILER "${_termux_llvm}/clang++")
else()
  set(CMAKE_C_COMPILER clang)
  set(CMAKE_CXX_COMPILER clang++)
endif()
# Termux's clang targets API 24 but links against the phone's own libc
# (/system/lib64/libc.so), so link-only checks (check_function_exists,
# AC_CHECK_FUNCS) find functions the API 24 headers hide, e.g. curl's
# memset_explicit. Target the phone's API level (Android 16 = 36; bump it
# after an Android upgrade) so headers and libc agree. As flags, not
# CMAKE_<LANG>_COMPILER_TARGET, so it reaches autotools and meson ports too.
set(_termux_target "--target=aarch64-unknown-linux-android36")
string(APPEND CMAKE_C_FLAGS_INIT " ${_termux_target}")
string(APPEND CMAKE_CXX_FLAGS_INIT " ${_termux_target}")
string(APPEND CMAKE_ASM_FLAGS_INIT " ${_termux_target}")
# CMAKE_SYSTEM_NAME set by the triplet makes CMake treat the build as a cross
# build and leave CMAKE_SYSTEM_PROCESSOR empty; libyuv then left out its NEON,
# SVE and SME rows while its headers still called them (undefined
# I210ToARGBRow_SVE2 when linking QtMediaPlayer's termux build, 2026-10-20).
set(CMAKE_SYSTEM_PROCESSOR aarch64)
