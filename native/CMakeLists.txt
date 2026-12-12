# native: runs a command in native Termux from the Fedora container
# (main.cpp). A project of its own, with nothing from vcpkg, because it has
# to exist before everything else: the OwlView's tools/termux/setup-termux.py
# builds it, natively in Termux, right after the container is made:
#   cmake -S native -B <build> -G Ninja -DNATIVE_ROOTFS=<the container's root>
#   cmake --build <build> && cmake --install <build> --prefix $PREFIX
# Its logic (native_run.cpp) is tested in the maestro's tests
# (tests/test_native.cpp, the label [native]).
cmake_minimum_required(VERSION 3.28)
project(native LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

set(NATIVE_ROOTFS "" CACHE STRING
    "The container's root as native Termux sees it (empty: native_run.h's default)")

add_executable(native main.cpp native_run.cpp native_run.h)
target_compile_options(native PRIVATE -Wall -Wextra -Wpedantic)
if(NATIVE_ROOTFS)
  target_compile_definitions(native PRIVATE "NATIVE_ROOTFS=\"${NATIVE_ROOTFS}\"")
endif()
install(TARGETS native RUNTIME DESTINATION bin)
