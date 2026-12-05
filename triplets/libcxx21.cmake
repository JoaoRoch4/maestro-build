# SPDX-License-Identifier: BSD-3-Clause
#
# The phone's C++ library in the cloud (the user, 2026-12-05: the cloud on
# exactly the phone's tools, as OwlView's workflows): libc++ 21, the one
# Termux ships (its __config says _LIBCPP_VERSION 210000), which the phone's
# clang 22 (~/llvm-22) builds maestro against and Termux's clang 21 builds
# vcpkg's libraries against. The runner's libstdc++ let two errors only
# libc++ gives reach main (2026-12-05: std::to_string of a file_time_type's
# __int128 rep, and std::chrono::clock_cast, which libc++ 21 lacks).
#
# For any clang: libc++ 21's headers and library come from apt.llvm.org's
# clang++-21 (libc++-21-dev), which knows where they are; another clang (the
# preset ci's clang 22) is pointed at them. Chainloaded by the preset ci
# (VCPKG_CHAINLOAD_TOOLCHAIN_FILE) and by the triplet's own toolchain
# (libcxx21-toolchain.cmake). A toolchain file is read more than once.
if(NOT _MAESTRO_LIBCXX21)
  set(_MAESTRO_LIBCXX21 1)

  # The include dirs clang++-21 searches for libc++, in its order: a
  # per-target one (with __config_site) when there is one, then the rest.
  # Its -v output names each twice (the cc1 command, quoted, and the search
  # list), and a missing one as "ignoring nonexistent directory".
  execute_process(
    COMMAND clang++-21 -stdlib=libc++ -E -v -x c++ /dev/null
    OUTPUT_QUIET ERROR_VARIABLE _maestro_verbose COMMAND_ERROR_IS_FATAL ANY)
  string(REGEX MATCHALL "[^ \n\"]+/c\\+\\+/v1" _maestro_found
               "${_maestro_verbose}")
  set(_maestro_dirs "")
  foreach(_maestro_dir IN LISTS _maestro_found)
    if(IS_DIRECTORY "${_maestro_dir}")
      file(REAL_PATH "${_maestro_dir}" _maestro_dir)
      list(APPEND _maestro_dirs "${_maestro_dir}")
    endif()
  endforeach()
  list(REMOVE_DUPLICATES _maestro_dirs)
  if(NOT _maestro_dirs)
    message(FATAL_ERROR "libc++ 21: clang++-21 found no c++/v1 headers "
                        "(libc++-21-dev?):\n${_maestro_verbose}")
  endif()

  execute_process(
    COMMAND clang++-21 -stdlib=libc++ -print-file-name=libc++.so
    OUTPUT_VARIABLE _maestro_lib OUTPUT_STRIP_TRAILING_WHITESPACE
    COMMAND_ERROR_IS_FATAL ANY)
  if(NOT IS_ABSOLUTE "${_maestro_lib}")
    message(FATAL_ERROR "libc++ 21: clang++-21 found no libc++.so")
  endif()
  get_filename_component(_maestro_lib_dir "${_maestro_lib}" DIRECTORY)
  file(REAL_PATH "${_maestro_lib_dir}" _maestro_lib_dir)

  # -stdlib++-isystem takes the place of the compiler's own libc++ headers;
  # libc++.so is a linker script that brings libc++abi along.
  set(_maestro_cxx "-stdlib=libc++")
  foreach(_maestro_dir IN LISTS _maestro_dirs)
    string(APPEND _maestro_cxx " -stdlib++-isystem ${_maestro_dir}")
  endforeach()
  set(_maestro_link
      "-stdlib=libc++ -L${_maestro_lib_dir} -Wl,-rpath,${_maestro_lib_dir}")
  string(APPEND CMAKE_CXX_FLAGS_INIT " ${_maestro_cxx}")
  foreach(_maestro_kind EXE SHARED MODULE)
    string(APPEND CMAKE_${_maestro_kind}_LINKER_FLAGS_INIT " ${_maestro_link}")
  endforeach()
  message(STATUS "libc++ 21: ${_maestro_dirs}; ${_maestro_lib_dir}")
endif()
