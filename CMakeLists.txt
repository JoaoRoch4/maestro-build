# SPDX-License-Identifier: BSD-3-Clause
#
# maestro: OwlView's buildApk.py in C++, with a menu for the arrow keys and
# touch (docs/superpowers/specs/2026-11-17-maestro-design.md). A CMake project
# of its own, set up as codeindex/ is: built natively on Termux (preset termux,
# the LLVM 22 of ~/llvm-22: the binary that builds the app) and in the cloud
# (preset ci, .github/workflows/maestro.yml: clang 22 from apt.llvm.org); the
# app's build never sees it.
cmake_minimum_required(VERSION 3.28)
project(maestro VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
add_compile_options(-Wall -Wextra -Wpedantic)

find_package(ftxui CONFIG REQUIRED)
find_package(reflectcpp CONFIG REQUIRED)
# A prettier output (the user, 2026-12-01): colors and styled text, and the
# commands' output read as UTF-8.
find_package(fmt CONFIG REQUIRED)
# termcolor's port at this baseline installs its CMake package one folder too
# deep (share/termcolor/termcolor/: its portfile names lib/cmake/${port}, a
# variable vcpkg doesn't set), where find_package can't see it; the library is
# one header, so its folder is enough.
find_path(MAESTRO_TERMCOLOR_INCLUDE termcolor/termcolor.hpp REQUIRED)
find_package(utf8cpp CONFIG REQUIRED)
# Animation in the terminal (the user, 2026-12-01): the steps' progress bars
# and spinners.
find_package(indicators CONFIG REQUIRED)
find_package(Catch2 3 CONFIG REQUIRED)

# What only Termux needs (the termux preset sets it).
option(MAESTRO_TERMUX "Building natively on Termux" OFF)

# Everything without a terminal or a phone: the program and the tests link it.
add_library(maestro_core STATIC
  src/commands.cpp
  src/menu_model.cpp
  src/options.cpp
  src/process.cpp
  src/project.cpp
  src/settings.cpp
  src/target.cpp
)
target_include_directories(maestro_core PUBLIC src)
target_compile_definitions(maestro_core PUBLIC
  MAESTRO_VERSION="${PROJECT_VERSION}")
target_include_directories(maestro_core SYSTEM PUBLIC
  ${MAESTRO_TERMCOLOR_INCLUDE})
target_link_libraries(maestro_core PUBLIC reflectcpp::reflectcpp fmt::fmt
  utf8cpp::utf8cpp indicators::indicators)

# Every executable links it: Bionic wants their TLS aligned to 64
# (src/tls_align.cpp says why).
add_library(maestro_tls_align OBJECT src/tls_align.cpp)
if(MAESTRO_TERMUX)
  target_compile_options(maestro_tls_align PRIVATE -fno-emulated-tls)
endif()

add_executable(maestro src/main.cpp src/menu.cpp)
target_link_libraries(maestro PRIVATE maestro_core maestro_tls_align
  ftxui::screen ftxui::dom ftxui::component)
# On the PATH (the user, 2026-12-01: "coloca no path"): the termux preset's
# prefix is Termux's ~/.local, whose bin/ ~/.termux_env.sh puts on the PATH;
# `cmake --install build-termux` copies it there. A copy, not a link into a
# checkout: it builds the remembered project from anywhere.
install(TARGETS maestro RUNTIME DESTINATION bin)

enable_testing()
add_executable(maestro_tests
  tests/test_menu.cpp
  tests/test_options.cpp
  tests/test_project.cpp
)
target_link_libraries(maestro_tests PRIVATE maestro_core maestro_tls_align
                                            Catch2::Catch2WithMain)
# Catch2 built for Termux's Android writes to logcat (__android_log_write), and
# its CMake package doesn't link liblog; Termux has no stub, the system has it.
if(MAESTRO_TERMUX)
  find_library(MAESTRO_ANDROID_LOG log PATHS /system/lib64 NO_DEFAULT_PATH
               REQUIRED)
  target_link_libraries(maestro_tests PRIVATE ${MAESTRO_ANDROID_LOG})
endif()
include(Catch)
# Each Catch2 tag ([options], [menu]...) is a ctest label: ctest -L options.
catch_discover_tests(maestro_tests DISCOVERY_MODE PRE_TEST
                     ADD_TAGS_AS_LABELS)

# The option table against buildapk/cli.py's parser: an option added there
# fails here until the table has it too. cli.py needs only Python's standard
# library, so any python3 will do (it only reads).
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
  add_test(NAME cli_drift
    COMMAND Python3::Interpreter
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_drift.py
            $<TARGET_FILE:maestro>
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/..)
  set_tests_properties(cli_drift PROPERTIES LABELS drift)
endif()
