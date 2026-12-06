// SPDX-License-Identifier: BSD-3-Clause

#include "compiler.h"

#include <PCH.h>

namespace maestro {

namespace fs = std::filesystem;

namespace {

// A `set(<name> "<value>")` line's value, as CMakeCXXCompiler.cmake writes
// each one (the quote right after the name: CMAKE_CXX_COMPILER doesn't take
// CMAKE_CXX_COMPILER_ARG1's line).
std::optional<std::string> cmake_setting(const std::string& text,
                                         std::string_view name) {
  const std::regex line(std::format(R"re(set\({} "([^"]*)"\))re", name));
  std::smatch found;
  if (!std::regex_search(text, found, line)) return std::nullopt;
  return found[1].str();
}

}  // namespace

std::optional<ConfiguredCompiler> configured_compiler(
    const fs::path& build_dir) {
  std::optional<fs::path> newest;
  fs::file_time_type newest_time;
  std::error_code error;
  for (fs::directory_iterator it(build_dir / "CMakeFiles", error), end;
       !error && it != end; it.increment(error)) {
    const fs::path made = it->path() / "CMakeCXXCompiler.cmake";
    std::error_code missing;
    const auto when = fs::last_write_time(made, missing);
    if (!missing && (!newest || when > newest_time)) {
      newest = made;
      newest_time = when;
    }
  }
  if (!newest) return std::nullopt;
  std::ifstream in(*newest);
  const std::string text{std::istreambuf_iterator<char>(in), {}};
  std::optional<std::string> version =
      cmake_setting(text, "CMAKE_CXX_COMPILER_VERSION");
  if (!version) return std::nullopt;
  return ConfiguredCompiler{
      .path = cmake_setting(text, "CMAKE_CXX_COMPILER").value_or(""),
      .version = std::move(*version)};
}

std::optional<std::string> clang_version(std::string_view answer) {
  // Termux's (`clang version 23.1.7 (…)`) and the NDK's (`Android (…)
  // clang version 21.0.0 (…)`) alike.
  static const std::regex kClangSays(R"(clang version (\d+\.\d+\.\d+))");
  std::match_results<std::string_view::const_iterator> found;
  if (!std::regex_search(answer.begin(), answer.end(), found, kClangSays)) {
    return std::nullopt;
  }
  return found[1].str();
}

}  // namespace maestro
