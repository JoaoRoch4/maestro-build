// SPDX-License-Identifier: BSD-3-Clause

#include "readyapk.h"

#include <PCH.h>

namespace maestro {

namespace fs = std::filesystem;

namespace {

// A file's first line, blanks trimmed; empty when there is none.
std::string first_line(const fs::path& file) {
  std::ifstream in(file);
  std::string line;
  if (!in || !std::getline(in, line)) return {};
  const auto blank = [](unsigned char c) { return std::isspace(c) != 0; };
  const auto start = std::ranges::find_if_not(line, blank);
  const auto stop = std::ranges::find_if_not(line.rbegin(), line.rend(), blank);
  if (start == line.end()) return {};
  return {start, stop.base()};
}

}  // namespace

ReadyApk::ReadyApk(Target target, fs::path root, Packages packages)
    : target_(std::move(target)),
      root_(std::move(root)),
      packages_(std::move(packages)) {}

std::string ReadyApk::version() const {
  for (const fs::path& file :
       {root_ / target_.build_dir / kVersionFile, root_ / kVersionFile}) {
    if (std::string text = first_line(file); !text.empty()) return text;
  }
  return "unknown";
}

fs::path ReadyApk::path() const {
  return root_ / kReady /
         std::format("{}-{}.apk", target_.variant().package(packages_),
                     version());
}

std::expected<fs::path, std::string> ReadyApk::keep() const {
  const fs::path copy = path();
  std::error_code error;
  fs::create_directories(copy.parent_path(), error);
  if (!error) {
    fs::copy_file(root_ / target_.signed_apk(), copy,
                  fs::copy_options::overwrite_existing, error);
  }
  if (error) {
    return std::unexpected(std::format("ready-apk: can't copy {}: {}",
                                       target_.signed_apk(), error.message()));
  }
  return copy;
}

}  // namespace maestro
