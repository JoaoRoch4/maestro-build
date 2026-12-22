// SPDX-License-Identifier: BSD-3-Clause

#include "host.h"

#include <PCH.h>

#include "project.h"

namespace maestro {

namespace fs = std::filesystem;

namespace {

// A program of that name in one of the PATH's folders.
bool on_path(std::string_view program) {
  const char* path = std::getenv("PATH");
  std::string_view dirs = path == nullptr ? "" : path;
  std::error_code error;
  while (!dirs.empty()) {
    const auto colon = dirs.find(':');
    if (fs::exists(fs::path(dirs.substr(0, colon)) / program, error)) {
      return true;
    }
    if (colon == std::string_view::npos) break;
    dirs.remove_prefix(colon + 1);
  }
  return false;
}

}  // namespace

Host::Host() {
  std::error_code error;
  termux_ = fs::is_directory(kTermuxPrefix, error);
  on_pc_ = !termux_ && !on_path("native");
  const char* home = std::getenv("HOME");
  if (home != nullptr) home_ = home;
}

std::vector<std::pair<std::string, std::string>> Host::missing_environment(
    bool termux, std::string_view prefix) {
  if (!termux || !prefix.empty()) return {};
  return {{"PREFIX", std::string(kTermuxPrefix)}};
}

std::filesystem::path Host::downloads() const {
  if (termux_) return kSharedDownloads;
  return std::filesystem::path(home_) / "Downloads";
}

fs::path Host::config_path() const {
  return config_file(std::getenv("XDG_CONFIG_HOME"), std::getenv("HOME"));
}

}  // namespace maestro
