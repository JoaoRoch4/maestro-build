// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_PCH_H
#define MAESTRO_PCH_H

// Every external header maestro uses, and the ones it will (the user,
// 2026-12-01: "crie um pch incluindo todas as bibliotecas usadas e futuras +
// todos os include externos"): the standard library, POSIX, and the vcpkg
// libraries of vcpkg.json. Precompiled once (CMakeLists.txt's
// target_precompile_headers) and included by every module in place of its
// own external includes; never a header of maestro's, so a change to one
// recompiles only its own users. Each include is an IWYU export: clangd's
// include-cleaner then takes <PCH.h> as what provides them, and no module's
// include of it reads as unused.

// The C++23 standard library.
#include <algorithm>           // IWYU pragma: export
#include <any>                 // IWYU pragma: export
#include <array>               // IWYU pragma: export
#include <atomic>              // IWYU pragma: export
#include <barrier>             // IWYU pragma: export
#include <bit>                 // IWYU pragma: export
#include <bitset>              // IWYU pragma: export
#include <cassert>             // IWYU pragma: export
#include <cctype>              // IWYU pragma: export
#include <cerrno>              // IWYU pragma: export
#include <charconv>            // IWYU pragma: export
#include <chrono>              // IWYU pragma: export
#include <cinttypes>           // IWYU pragma: export
#include <climits>             // IWYU pragma: export
#include <cmath>               // IWYU pragma: export
#include <compare>             // IWYU pragma: export
#include <concepts>            // IWYU pragma: export
#include <condition_variable>  // IWYU pragma: export
#include <coroutine>           // IWYU pragma: export
#include <csignal>             // IWYU pragma: export
#include <cstddef>             // IWYU pragma: export
#include <cstdint>             // IWYU pragma: export
#include <cstdio>              // IWYU pragma: export
#include <cstdlib>             // IWYU pragma: export
#include <cstring>             // IWYU pragma: export
#include <ctime>               // IWYU pragma: export
#include <deque>               // IWYU pragma: export
#include <exception>           // IWYU pragma: export
#include <expected>            // IWYU pragma: export
#include <filesystem>          // IWYU pragma: export
#include <format>              // IWYU pragma: export
#include <fstream>             // IWYU pragma: export
#include <functional>          // IWYU pragma: export
#include <future>              // IWYU pragma: export
#include <initializer_list>    // IWYU pragma: export
#include <iomanip>             // IWYU pragma: export
#include <ios>                 // IWYU pragma: export
#include <iostream>            // IWYU pragma: export
#include <istream>             // IWYU pragma: export
#include <iterator>            // IWYU pragma: export
#include <latch>               // IWYU pragma: export
#include <limits>              // IWYU pragma: export
#include <list>                // IWYU pragma: export
#include <locale>              // IWYU pragma: export
#include <map>                 // IWYU pragma: export
#include <memory>              // IWYU pragma: export
#include <mutex>               // IWYU pragma: export
#include <numbers>             // IWYU pragma: export
#include <numeric>             // IWYU pragma: export
#include <optional>            // IWYU pragma: export
#include <ostream>             // IWYU pragma: export
#include <print>               // IWYU pragma: export
#include <queue>               // IWYU pragma: export
#include <random>              // IWYU pragma: export
#include <ranges>              // IWYU pragma: export
#include <ratio>               // IWYU pragma: export
#include <regex>               // IWYU pragma: export
#include <semaphore>           // IWYU pragma: export
#include <set>                 // IWYU pragma: export
#include <shared_mutex>        // IWYU pragma: export
#include <source_location>     // IWYU pragma: export
#include <span>                // IWYU pragma: export
#include <sstream>             // IWYU pragma: export
#include <stack>               // IWYU pragma: export
#include <stdexcept>           // IWYU pragma: export
#include <stop_token>          // IWYU pragma: export
#include <string>              // IWYU pragma: export
#include <string_view>         // IWYU pragma: export
#include <system_error>        // IWYU pragma: export
#include <thread>              // IWYU pragma: export
#include <tuple>               // IWYU pragma: export
#include <type_traits>         // IWYU pragma: export
#include <typeindex>           // IWYU pragma: export
#include <typeinfo>            // IWYU pragma: export
#include <unordered_map>       // IWYU pragma: export
#include <unordered_set>       // IWYU pragma: export
#include <utility>             // IWYU pragma: export
#include <variant>             // IWYU pragma: export
#include <vector>              // IWYU pragma: export
// What not every standard library has yet (libc++ 22 on Termux, libstdc++
// in the cloud's and the container's builds).
#if __has_include(<flat_map>)
#include <flat_map>  // IWYU pragma: export
#endif
#if __has_include(<flat_set>)
#include <flat_set>  // IWYU pragma: export
#endif
#if __has_include(<generator>)
#include <generator>  // IWYU pragma: export
#endif
#if __has_include(<mdspan>)
#include <mdspan>  // IWYU pragma: export
#endif

// POSIX: processes, signals, files, the terminal and the sockets of the
// adb port scan (phone.cpp) (Bionic and glibc).
#include <arpa/inet.h>   // IWYU pragma: export
#include <fcntl.h>       // IWYU pragma: export
#include <netinet/in.h>  // IWYU pragma: export
#include <poll.h>        // IWYU pragma: export
#include <spawn.h>       // IWYU pragma: export
#include <sys/ioctl.h>   // IWYU pragma: export
#include <sys/socket.h>  // IWYU pragma: export
#include <sys/stat.h>    // IWYU pragma: export
#include <sys/types.h>   // IWYU pragma: export
#include <sys/wait.h>    // IWYU pragma: export
#include <termios.h>     // IWYU pragma: export
#include <unistd.h>      // IWYU pragma: export

// vcpkg.json's libraries. The menu (ftxui, all of it).
#include <ftxui/ftxui.hpp>  // IWYU pragma: export
// The settings in YAML, and JSON beside them (reflect-cpp).
#include <rfl.hpp>       // IWYU pragma: export
#include <rfl/json.hpp>  // IWYU pragma: export
#include <rfl/yaml.hpp>  // IWYU pragma: export
// The prettier output: styled text (fmt), colors (termcolor), the commands'
// output read as UTF-8 (utfcpp).
#include <fmt/args.h>     // IWYU pragma: export
#include <fmt/chrono.h>   // IWYU pragma: export
#include <fmt/color.h>    // IWYU pragma: export
#include <fmt/format.h>   // IWYU pragma: export
#include <fmt/ostream.h>  // IWYU pragma: export
#include <fmt/ranges.h>   // IWYU pragma: export
#include <fmt/std.h>      // IWYU pragma: export
#include <utf8.h>         // IWYU pragma: export

#include <termcolor/termcolor.hpp>  // IWYU pragma: export
// The terminal's colors and colored lines (owl::term::print, from owl-stl's
// port ports/owl), after termcolor, as indicators must be.
#include <owl/term/print/color/gradient.h>  // IWYU pragma: export
#include <owl/term/print/color/paint.h>     // IWYU pragma: export
#include <owl/term/print/color/rgb.h>       // IWYU pragma: export
#include <owl/term/print/color/theme.h>     // IWYU pragma: export
#include <owl/term/print/color/tones.h>     // IWYU pragma: export
#include <owl/term/print/layout.h>          // IWYU pragma: export
#include <owl/term/print/line.h>            // IWYU pragma: export
#include <owl/term/print/look.h>            // IWYU pragma: export
#include <owl/term/print/terminal.h>        // IWYU pragma: export
#include <owl/term/print/termlook.h>        // IWYU pragma: export
// The animation in the terminal (indicators; its own copy of termcolor
// shares termcolor's include guard and functions).
#include <indicators/block_progress_bar.hpp>          // IWYU pragma: export
#include <indicators/cursor_control.hpp>              // IWYU pragma: export
#include <indicators/cursor_movement.hpp>             // IWYU pragma: export
#include <indicators/dynamic_progress.hpp>            // IWYU pragma: export
#include <indicators/indeterminate_progress_bar.hpp>  // IWYU pragma: export
#include <indicators/multi_progress.hpp>              // IWYU pragma: export
#include <indicators/progress_bar.hpp>                // IWYU pragma: export
#include <indicators/progress_spinner.hpp>            // IWYU pragma: export
#include <indicators/terminal_size.hpp>               // IWYU pragma: export

// TLS for maestro's own adb client, and SSH and SFTP from the phone to the
// computer in its own process: OpenSSL and libssh (vcpkg.json).
#include <libssh/libssh.h>  // IWYU pragma: export
#include <libssh/sftp.h>    // IWYU pragma: export
#include <openssl/err.h>    // IWYU pragma: export
#include <openssl/ssl.h>    // IWYU pragma: export
// For the plans ahead: GitHub, online and downloads (vcpkg.json): curl,
// SQLite and libgit2.
#include <curl/curl.h>  // IWYU pragma: export
#include <git2.h>       // IWYU pragma: export
#include <sqlite3.h>    // IWYU pragma: export
// For agents: an HTTP server and client (cpp-httplib, on OpenSSL).
#include <httplib.h>  // IWYU pragma: export

// The tests' frameworks, only in the test programs (MAESTRO_PCH_TESTS):
// Catch2, and GoogleTest with gmock beside it (MAESTRO_WITH_GTEST; both
// programs share this PCH). Both have FAIL and SUCCEED: GoogleTest's keep
// only their GTEST_ names.
#ifdef MAESTRO_PCH_TESTS
#include <catch2/catch_approx.hpp>                     // IWYU pragma: export
#include <catch2/catch_template_test_macros.hpp>       // IWYU pragma: export
#include <catch2/catch_test_macros.hpp>                // IWYU pragma: export
#include <catch2/generators/catch_generators_all.hpp>  // IWYU pragma: export
#include <catch2/matchers/catch_matchers_all.hpp>      // IWYU pragma: export
#if defined(MAESTRO_WITH_GTEST) && __has_include(<gtest/gtest.h>)
#define GTEST_DONT_DEFINE_FAIL 1
#define GTEST_DONT_DEFINE_SUCCEED 1
#include <gmock/gmock.h>  // IWYU pragma: export
#include <gtest/gtest.h>  // IWYU pragma: export
#endif
#endif

#endif  // MAESTRO_PCH_H
