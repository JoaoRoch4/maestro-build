# SPDX-License-Identifier: BSD-3-Clause
#
# maestro: OwlView's buildApk.py in C++, with a menu for the arrow keys and
# touch (docs/design.md). A repository of its own since 2026-12-03
# (JoaoRoch4/maestro-build; before, maestro/ in OwlView's): built natively on
# Termux (preset termux, the LLVM 22 of ~/llvm-22: the binary that builds the
# app; native sh -c 'cmake --preset termux && cmake --build --preset termux')
# and in the cloud (preset ci,
# .github/workflows/maestro.yml: clang 22 from apt.llvm.org).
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
# TLS for its own adb client, and SSH and SFTP from the phone to the computer
# in maestro's own process (the user, 2026-12-01: "e usar o open pro adb",
# "pode ligar", "usa o do processo"): OpenSSL, which libssh needs too.
find_package(OpenSSL REQUIRED)
find_package(libssh CONFIG REQUIRED)
find_package(Catch2 3 CONFIG REQUIRED)
# Beside Catch2, for what runs git, gh and the steps against a fake Runner
# (the user, 2026-12-01): GoogleTest with gmock.
find_package(GTest CONFIG REQUIRED)

# What only Termux needs (the termux preset sets it).
option(MAESTRO_TERMUX "Building natively on Termux" OFF)

# Every external header maestro uses or will (src/PCH.h: the standard library,
# POSIX and vcpkg.json's libraries; the user, 2026-12-01), which every module
# includes in place of its own. maestro_pch carries what that header needs, so
# every target including it can; the PCH itself is built once, in
# maestro_core, and reused by the targets with its flags (REUSE_FROM below).
add_library(maestro_pch INTERFACE)
target_include_directories(maestro_pch SYSTEM INTERFACE
  ${MAESTRO_TERMCOLOR_INCLUDE})
target_link_libraries(maestro_pch INTERFACE reflectcpp::reflectcpp fmt::fmt
  utf8cpp::utf8cpp indicators::indicators ftxui::screen ftxui::dom
  ftxui::component ssh OpenSSL::SSL OpenSSL::Crypto)
# Without the PCH's timestamp in it, ccache can reuse the objects built with it
# (its documentation asks for this with clang); it also needs the presets'
# CCACHE_SLOPPINESS, as the app's build does.
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  target_compile_options(maestro_pch INTERFACE
    "SHELL:-Xclang -fno-pch-timestamp")
endif()

# Everything without a terminal or a phone: the program and the tests link it.
add_library(maestro_core STATIC
  src/apkoutput.cpp
  src/astdump.cpp
  src/boost.cpp
  src/buildcleanup.cpp
  src/buildlayout.cpp
  src/cloudstep.cpp
  src/cmakestep.cpp
  src/codeindexstep.cpp
  src/commands.cpp
  src/cppchecks.cpp
  src/devicesteps.cpp
  src/gradlestep.cpp
  src/signstep.cpp
  src/host.cpp
  src/jobs.cpp
  src/kotlindaemons.cpp
  src/linecolor.cpp
  src/lintstep.cpp
  src/menu_model.cpp
  src/options.cpp
  src/packages.cpp
  src/phone.cpp
  src/presets.cpp
  src/process.cpp
  src/project.cpp
  src/readyapk.cpp
  src/reporter.cpp
  src/runs.cpp
  src/settings.cpp
  src/steps.cpp
  src/target.cpp
  src/vcpkgstep.cpp
)
target_include_directories(maestro_core PUBLIC src)
# MAESTRO_SOURCE_DIR: this folder, where the steps not in C++ yet are (py/,
# MAESTRO_STEPS_HOME names another) and which is never a project to build
# (src/project.h). The native build sees it through Termux's path to the
# container, the path its executable runs with.
target_compile_definitions(maestro_core PUBLIC
  MAESTRO_VERSION="${PROJECT_VERSION}"
  MAESTRO_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(maestro_core PUBLIC maestro_pch)
target_precompile_headers(maestro_core PRIVATE src/PCH.h)

# Every executable links it: Bionic wants their TLS aligned to 64
# (src/tls_align.cpp says why).
add_library(maestro_tls_align OBJECT src/tls_align.cpp)
if(MAESTRO_TERMUX)
  target_compile_options(maestro_tls_align PRIVATE -fno-emulated-tls)
endif()

# What talks to the terminal: the menu, and while the work runs the questions
# and the spinner, each on a std::jthread of its own (the user, 2026-12-01:
# waiting for an answer never freezes maestro).
add_library(maestro_ui STATIC src/menu.cpp src/ui.cpp)
target_link_libraries(maestro_ui PUBLIC maestro_core ftxui::screen ftxui::dom
  ftxui::component)
target_precompile_headers(maestro_ui REUSE_FROM maestro_core)

# The program: its commands and the queries of other programs. main.cpp holds
# one instance of Maestro and one call (the user, 2026-12-01); every class is
# under the empty MaestroBase (src/maestrobase.h), as the app's are under
# AppBase.
add_library(maestro_app STATIC src/maestro.cpp src/queries.cpp
                               src/session.cpp src/testrun.cpp)
target_link_libraries(maestro_app PUBLIC maestro_ui)
target_precompile_headers(maestro_app REUSE_FROM maestro_core)

add_executable(maestro src/main.cpp)
target_link_libraries(maestro PRIVATE maestro_app maestro_tls_align)
target_precompile_headers(maestro REUSE_FROM maestro_core)
# On the PATH (the user, 2026-12-01: "coloca no path"): the termux preset's
# prefix is Termux's ~/.local, whose bin/ ~/.termux_env.sh puts on the PATH;
# `cmake --install build-termux` copies it there. A copy, not a link into a
# checkout: it builds the remembered project from anywhere.
install(TARGETS maestro RUNTIME DESTINATION bin)

enable_testing()
# The tests, in two programs, one per framework (each has its own main):
# Catch2's for the logic (maestro_tests) and GoogleTest's with gmock for
# what runs programs through a fake Runner (maestro_gtests).
set(MAESTRO_TEST_LIBS maestro_app maestro_tls_align Catch2::Catch2
                      GTest::gtest GTest::gmock)
add_executable(maestro_tests
  tests/test_buildcleanup.cpp
  tests/test_buildlayout.cpp
  tests/test_kotlindaemons.cpp
  tests/test_linecolor.cpp
  tests/test_menu.cpp
  tests/test_options.cpp
  tests/test_project.cpp
  tests/test_runs.cpp
  tests/test_steps.cpp
  tests/test_ui.cpp
)
target_link_libraries(maestro_tests PRIVATE ${MAESTRO_TEST_LIBS}
                                            Catch2::Catch2WithMain)
add_executable(maestro_gtests
  tests/gtest_boost.cpp
  tests/gtest_checks.cpp
  tests/gtest_cloudstep.cpp
  tests/gtest_cmakestep.cpp
  tests/gtest_devicesteps.cpp
  tests/gtest_phone.cpp
  tests/gtest_signstep.cpp
  tests/gtest_codeindexstep.cpp
  tests/gtest_testrun.cpp
  tests/gtest_vcpkgstep.cpp
)
target_link_libraries(maestro_gtests PRIVATE ${MAESTRO_TEST_LIBS}
                                             GTest::gmock_main)
# The tests' own PCH: the same src/PCH.h, with both frameworks (Catch2, and
# GoogleTest with gmock: MAESTRO_WITH_GTEST) under MAESTRO_PCH_TESTS, which
# the program's targets never see. Built once, in maestro_tests, and reused
# by maestro_gtests, whose flags are the same.
foreach(_tests maestro_tests maestro_gtests)
  target_compile_definitions(${_tests} PRIVATE MAESTRO_PCH_TESTS
                                               MAESTRO_WITH_GTEST)
  # Catch2 built for Termux's Android writes to logcat
  # (__android_log_write), and its CMake package doesn't link liblog;
  # Termux has no stub, the system has it.
  if(MAESTRO_TERMUX)
    find_library(MAESTRO_ANDROID_LOG log PATHS /system/lib64 NO_DEFAULT_PATH
                 REQUIRED)
    target_link_libraries(${_tests} PRIVATE ${MAESTRO_ANDROID_LOG})
  endif()
endforeach()
target_precompile_headers(maestro_tests PRIVATE src/PCH.h)
target_precompile_headers(maestro_gtests REUSE_FROM maestro_tests)
include(Catch)
# Each Catch2 tag ([options], [menu]...) is a ctest label: ctest -L options.
catch_discover_tests(maestro_tests DISCOVERY_MODE PRE_TEST
                     ADD_TAGS_AS_LABELS)
# GoogleTest's, each test labelled gtest: ctest -L gtest.
include(GoogleTest)
gtest_discover_tests(maestro_gtests DISCOVERY_MODE PRE_TEST
                     PROPERTIES LABELS gtest)

# The option table against py/'s parser (steps/cli.py), while the
# bridge lives: an option added on one side fails here until the other has it
# too. On the steps' own Python 3.15 through uv, as maestro runs them
# (src/steps.cpp): never the system Python, which find_package(Python3)
# would find. It goes with the bridge.
find_program(MAESTRO_UV uv)
if(MAESTRO_UV)
  if(MAESTRO_TERMUX)
    set(_steps_env .venv-termux)
    set(_steps_python
        /data/data/com.termux/files/home/python-3.15/bin/python3.15)
    set(_steps_downloads UV_PYTHON_DOWNLOADS=never)
  else()
    set(_steps_env .venv-linux)
    set(_steps_python 3.15)
    set(_steps_downloads)
  endif()
  set(_steps_home ${CMAKE_CURRENT_SOURCE_DIR}/py)
  add_test(NAME cli_drift
    COMMAND env UV_PROJECT_ENVIRONMENT=${_steps_home}/${_steps_env}
            ${_steps_downloads}
            ${MAESTRO_UV} run --quiet --project ${_steps_home}
            --python ${_steps_python}
            python ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_drift.py
            $<TARGET_FILE:maestro>
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
  set_tests_properties(cli_drift PROPERTIES LABELS drift)
endif()
