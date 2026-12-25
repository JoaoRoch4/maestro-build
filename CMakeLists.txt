# SPDX-License-Identifier: BSD-3-Clause
#
# maestro: OwlView's buildApk.py in C++, with a menu for the arrow keys and
# touch (docs/design.md). A repository of its own since 2026-12-03
# (JoaoRoch4/maestro-build; before, maestro/ in OwlView's): built natively on
# Termux (preset termux, the LLVM 23 of ~/llvm-23: the binary that builds the
# app; native sh -c 'cmake --preset termux && cmake --build --preset termux')
# and as a Linux program (preset fedora: glibc, libstdc++, clang 23) in the
# proot's Fedora and in the cloud (.github/workflows/maestro.yml, Ubuntu
# arm64, which keeps the executable).
cmake_minimum_required(VERSION 3.28)
project(maestro VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# No C++ module here, so nothing scans for them. CMake scans every C++20
# source by default, and a scanned source never enters a unity block: until
# 2026-12-22 cmake/unity.cmake's blocks were listed and none compiled (the
# user: "Faz a compilação do maestro usar unity").
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
add_compile_options(-Wall -Wextra -Wpedantic)
# The thread-safety analysis as errors (src/core/attributes.h).
include(cmake/threadsafety.cmake)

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
# The terminal's colors and colored lines, maestro's own until 2026-12-12 and
# now owl::term::print in owl-stl (the user: "coloca em owl::term::ui e
# term::print", "e ::print::color", "os outros só vão usar os templates"),
# through the overlay port ports/owl with its feature term.
find_package(owl 0.7 CONFIG REQUIRED)
find_package(utf8cpp CONFIG REQUIRED)
# Animation in the terminal (the user, 2026-12-01): the steps' progress bars
# and spinners.
find_package(indicators CONFIG REQUIRED)
# TLS for its own adb client, and SSH and SFTP from the phone to the computer
# in maestro's own process (the user, 2026-12-01: "e usar o open pro adb",
# "pode ligar", "usa o do processo"): OpenSSL, which libssh needs too.
find_package(OpenSSL REQUIRED)
find_package(libssh CONFIG REQUIRED)
# For the plans ahead (the user, 2026-12-05: "para uns planos pro futuro",
# GitHub, online and downloads in the program): curl, SQLite, and libgit2
# with OpenSSL and SSH (libssh2's, which comes with it).
find_package(CURL CONFIG REQUIRED)
find_package(unofficial-sqlite3 CONFIG REQUIRED)
find_package(libgit2 CONFIG REQUIRED)
# For agents (the same day: "ponte de debug pra agentes igual no owlview e
# mcp"): an HTTP server and client on OpenSSL (cpp-httplib, whose target
# defines CPPHTTPLIB_OPENSSL_SUPPORT). src/ts's TypeScript runs on Termux's
# Node, not in maestro ("usa o npm mesmo").
find_package(httplib CONFIG REQUIRED)
# The tests have a build of their own (the user, 2026-12-06: "primeiro tira
# os testes da build padrao", "todos os testes tem que ter build propria"):
# the presets termux-tests and fedora-tests turn this on, each in its own
# folder (build-termux-tests, build-fedora-tests); termux and fedora, the
# builds that make and install maestro, have no test at all.
option(MAESTRO_TESTS "Build the Catch2 and GoogleTest tests" OFF)
if(MAESTRO_TESTS)
  find_package(Catch2 3 CONFIG REQUIRED)
  # Beside Catch2, for what runs git, gh and the steps against a fake Runner
  # (the user, 2026-12-01): GoogleTest with gmock.
  find_package(GTest CONFIG REQUIRED)
endif()

# What only Termux needs (the termux preset sets it).
option(MAESTRO_TERMUX "Building for Termux, natively or by the NDK" OFF)
# The NDK's toolchain (the preset termux-ndk) asks for -fPIC in a library and
# -fPIE in a program, and a PCH made with one doesn't serve the other. Without
# it both are what Android's clang makes by itself, PIE, as on Termux.
if(MAESTRO_TERMUX AND CMAKE_CROSSCOMPILING)
  set(CMAKE_POSITION_INDEPENDENT_CODE OFF)
endif()

# Every external header maestro uses or will (src/PCH.h: the standard library,
# POSIX and vcpkg.json's libraries; the user, 2026-12-01), which every module
# includes in place of its own. maestro_pch carries what that header needs, so
# every target including it can; the PCH itself is built once, in
# maestro_core, and reused by the targets with its flags (REUSE_FROM below):
# a library's definitions (httplib's CPPHTTPLIB_OPENSSL_SUPPORT) come through
# here, so they are the same in every target that reuses it.
add_library(maestro_pch INTERFACE)
target_include_directories(maestro_pch SYSTEM INTERFACE
  ${MAESTRO_TERMCOLOR_INCLUDE})
target_link_libraries(maestro_pch INTERFACE reflectcpp::reflectcpp fmt::fmt
  utf8cpp::utf8cpp indicators::indicators ftxui::screen ftxui::dom
  ftxui::component ssh OpenSSL::SSL OpenSSL::Crypto CURL::libcurl
  unofficial::sqlite3::sqlite3 libgit2::libgit2package httplib::httplib
  owl::term-print)
# Without the PCH's timestamp in it, ccache can reuse the objects built with it
# (its documentation asks for this with clang); it also needs the presets'
# CCACHE_SLOPPINESS, as the app's build does.
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  target_compile_options(maestro_pch INTERFACE
    "SHELL:-Xclang -fno-pch-timestamp")
endif()

# Everything without a terminal or a phone: the program and the tests link it.
add_library(maestro_core STATIC
  src/app/commands.cpp
  src/app/mcp.cpp
  src/app/options.cpp
  src/app/reporter.cpp
  src/app/selfbuild.cpp
  src/app/npmbuild.cpp
  src/app/librarybuild.cpp
  src/app/shaderbuild.cpp
  src/app/soundbuild.cpp
  src/app/sourcetree.cpp
  src/checks/astdump.cpp
  src/checks/cppchecks.cpp
  src/checks/lintstep.cpp
  src/core/host.cpp
  src/core/jobs.cpp
  src/core/onlineclock.cpp
  src/core/process.cpp
  src/core/settings.cpp
  src/phone/boost.cpp
  src/phone/devicesteps.cpp
  src/phone/freememory.cpp
  src/phone/logcopy.cpp
  src/phone/phone.cpp
  src/project/buildcleanup.cpp
  src/project/buildlayout.cpp
  src/project/compiler.cpp
  src/project/packages.cpp
  src/project/presets.cpp
  src/project/project.cpp
  src/project/target.cpp
  src/run/front.cpp
  src/run/runlog.cpp
  src/run/runs.cpp
  src/run/worker.cpp
  src/steps/apkoutput.cpp
  src/steps/cloudstep.cpp
  src/steps/buildreasons.cpp
  src/steps/cmakestep.cpp
  src/steps/codeindexstep.cpp
  src/steps/gradlestep.cpp
  src/steps/kotlindaemons.cpp
  src/steps/readyapk.cpp
  src/steps/signstep.cpp
  src/steps/vcpkgstep.cpp
  src/ui/buildview.cpp
  src/ui/linecolor.cpp
  src/ui/messageline.cpp
  src/ui/menu_model.cpp
)
# Every folder of src/ is an include directory, so the #include "x.h" lines
# stay flat (cmake/sourcedirs.cmake, as OwlView's; the user, 2026-12-06:
# "organiza o dir do maestro em arvore como owl"). PUBLIC: every target that
# links maestro_core, the tests too, finds the headers.
include(cmake/sourcedirs.cmake)
maestro_source_dirs(MAESTRO_SOURCE_DIRS src)
target_include_directories(maestro_core PUBLIC ${MAESTRO_SOURCE_DIRS})
# MAESTRO_SOURCE_DIR: this folder, which is never a project to build
# (src/project/project.h). The native build sees it through Termux's path to the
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
# The windows (the user, 2026-12-06 and 2026-12-09: the AutorTodo.md's
# interface; "uma janelinha mais interessante em que o log do build é a sua
# parte da janela"): the Shell, its pages and layouts.
add_library(
  maestro_ui STATIC
  src/ui/menu.cpp
  src/ui/ui.cpp
  src/ui/buildconfig.cpp
  src/ui/buildpage.cpp
  src/ui/custombuild.cpp
  src/ui/frameclock.cpp
  src/ui/keys.cpp
  src/ui/listpage.cpp
  src/ui/optionspage.cpp
  src/ui/projectspage.cpp
  src/ui/palette.cpp
  src/ui/mainmenu.cpp
  src/ui/modal.cpp
  src/ui/page.cpp
  src/ui/screenlayout.cpp
  src/ui/screenlook.cpp
  src/ui/scrollpage.cpp
  src/ui/shell.cpp
  src/ui/snakegame.cpp
  src/ui/snakepage.cpp
  src/ui/welcomepage.cpp)
target_link_libraries(maestro_ui PUBLIC maestro_core ftxui::screen ftxui::dom
  ftxui::component)
target_precompile_headers(maestro_ui REUSE_FROM maestro_core)

# The program: its commands and the queries of other programs. main.cpp holds
# one instance of Maestro and one call (the user, 2026-12-01); every class is
# under the empty MaestroBase (src/core/maestrobase.h), as the app's are under
# AppBase.
add_library(maestro_app STATIC src/app/buildwindow.cpp src/app/doxyhost.cpp
                               src/app/maestro.cpp
                               src/app/queries.cpp src/app/selfwindow.cpp
                               src/app/session.cpp src/app/testrun.cpp)
target_link_libraries(maestro_app PUBLIC maestro_ui)
target_precompile_headers(maestro_app REUSE_FROM maestro_core)

# The libraries' sources in unity blocks, folder by folder (the user,
# 2026-12-06: "depois organiza um unity build"; cmake/unity.cmake). main.cpp
# and tls_align.cpp are alone in their targets, and the tests stay out.
include(cmake/unity.cmake)
maestro_unity(maestro_core maestro_ui maestro_app)

add_executable(maestro src/main.cpp)
target_link_libraries(maestro PRIVATE maestro_app maestro_tls_align)
target_precompile_headers(maestro REUSE_FROM maestro_core)
# On the PATH (the user, 2026-12-01: "coloca no path"): the termux preset's
# prefix is Termux's ~/.local, whose bin/ ~/.termux_env.sh puts on the PATH;
# `cmake --install build-termux` copies it there. A copy, not a link into a
# checkout: it builds the remembered project from anywhere.
install(TARGETS maestro RUNTIME DESTINATION bin)

# Only in the tests' own build (MAESTRO_TESTS, above).
if(MAESTRO_TESTS)
  enable_testing()
  # The tests, in two programs, one per framework (each has its own main):
  # Catch2's for the logic (maestro_tests) and GoogleTest's with gmock for
  # what runs programs through a fake Runner (maestro_gtests).
  set(MAESTRO_TEST_LIBS maestro_app maestro_tls_align Catch2::Catch2
                        GTest::gtest GTest::gmock)
  add_executable(maestro_tests
    tests/test_attributes.cpp
    tests/test_buildcleanup.cpp
    tests/test_buildlayout.cpp
    tests/test_buildguard.cpp
    tests/test_buildpage.cpp
    tests/test_buildview.cpp
    tests/test_frameclock.cpp
    tests/test_kotlindaemons.cpp
    tests/test_libraries.cpp
    tests/test_linecolor.cpp
    tests/test_mainmenu.cpp
    tests/test_menu.cpp
    tests/test_messageline.cpp
    tests/test_native.cpp
    native/native_run.cpp
    tests/test_screenlook.cpp
    tests/test_sidemenu.cpp
    tests/test_snake.cpp
    tests/test_onlineclock.cpp
    tests/test_options.cpp
    tests/test_project.cpp
    tests/test_runs.cpp
    tests/test_runlog.cpp
    tests/test_ui.cpp
    tests/test_uiwalk.cpp
    tests/test_themes.cpp
    tests/test_projects.cpp
    tests/test_welcomepage.cpp
  )
  target_link_libraries(maestro_tests PRIVATE ${MAESTRO_TEST_LIBS}
                                              Catch2::Catch2WithMain)
  # native/ (its own project, built before the maestro) is tested here.
  target_include_directories(maestro_tests PRIVATE native)
  add_executable(maestro_gtests
    tests/gtest_boost.cpp
    tests/gtest_checks.cpp
    tests/gtest_cloudstep.cpp
    tests/gtest_buildreasons.cpp
    tests/gtest_cmakestep.cpp
    tests/gtest_devicesteps.cpp
    tests/gtest_freememory.cpp
    tests/gtest_doxy.cpp
    tests/gtest_front.cpp
    tests/gtest_logcopy.cpp
    tests/gtest_mcp.cpp
    tests/gtest_phone.cpp
    tests/gtest_selfbuild.cpp
    tests/gtest_npmbuild.cpp
    tests/gtest_librarybuild.cpp
    tests/gtest_shaderbuild.cpp
    tests/gtest_soundbuild.cpp
    tests/gtest_signstep.cpp
    tests/gtest_codeindexstep.cpp
    tests/gtest_testrun.cpp
    tests/gtest_vcpkgstep.cpp
    tests/gtest_worker.cpp
  )
  target_link_libraries(maestro_gtests PRIVATE ${MAESTRO_TEST_LIBS}
                                               GTest::gmock_main)
  # The "log" Catch2's package asks for there, when the NDK builds it: the
  # NDK has no static one (tests/android_log.cpp).
  if(MAESTRO_TERMUX AND CMAKE_CROSSCOMPILING)
    add_library(log STATIC tests/android_log.cpp)
  endif()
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
    if(MAESTRO_TERMUX AND CMAKE_CROSSCOMPILING)
      # The preset termux-ndk-tests: whole executables, bionic's libc in them,
      # which any arm64 Linux runs without an Android around.
      target_link_options(${_tests} PRIVATE -static)
    elseif(MAESTRO_TERMUX)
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
endif()
