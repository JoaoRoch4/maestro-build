// SPDX-License-Identifier: BSD-3-Clause

#include "packages.h"

#include <PCH.h>

namespace maestro {

namespace fs = std::filesystem;

namespace {

constexpr std::string_view kHeader = "src/core/addresses.h";
constexpr std::string_view kCMake = "CMakeLists.txt";
// Kotlin's since OwlView 0.0.1; Groovy's on the legacy branch.
constexpr std::array<std::string_view, 2> kGradleFiles = {
    "android/build.gradle.kts", "android/build.gradle"};

// The file's text, empty when it isn't there.
std::string read_text(const fs::path& file) {
  std::ifstream in(file, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

// The first group of pattern's first match in text; empty without one.
std::string first_group(const std::string& text, const std::regex& pattern) {
  std::smatch match;
  return std::regex_search(text, match, pattern) ? match.str(1) : "";
}

}  // namespace

std::string address_macro(std::string_view header, std::string_view name) {
  const std::string joined = std::regex_replace(
      std::string(header), std::regex(R"(\\\n[ \t]*)"), std::string());
  const std::string prefix = std::format("#define {} \"", name);
  std::string_view rest = joined;
  while (!rest.empty()) {
    const size_t end = rest.find('\n');
    const std::string_view line = rest.substr(0, end);
    rest = end == std::string_view::npos ? std::string_view()
                                         : rest.substr(end + 1);
    if (line.size() <= prefix.size() || !line.starts_with(prefix) ||
        !line.ends_with('"')) {
      continue;
    }
    const std::string_view text =
        line.substr(prefix.size(), line.size() - prefix.size() - 1);
    // Anything after the closing quote, or an escape: no line CMake reads.
    if (text.find_first_of("\"\\") == std::string_view::npos) {
      return std::string(text);
    }
  }
  return {};
}

std::expected<Packages, std::string> read_packages(const fs::path& root) {
  const std::string header = read_text(root / kHeader);
  std::string classes = address_macro(header, "OWL_JAVA_PACKAGE");
  if (classes.empty()) {
    // A delimiter of its own: the pattern holds )" itself.
    classes = first_group(
        read_text(root / kCMake),
        std::regex(R"re(\bQT_ANDROID_PACKAGE_NAME\s+"([\w.]+)")re"));
  }
  if (classes.empty()) {
    return std::unexpected(std::format(
        "{}: no package for the app's classes: neither `#define "
        "OWL_JAVA_PACKAGE \"<package>\"` in {} nor QT_ANDROID_PACKAGE_NAME "
        "\"<package>\" in {}",
        root.string(), kHeader, kCMake));
  }
  if (std::string app = address_macro(header, "OWL_APP_ID"); !app.empty()) {
    return Packages{std::move(app), std::move(classes)};
  }
  std::string gradle;
  for (const std::string_view file : kGradleFiles) {
    gradle = read_text(root / file);
    if (!gradle.empty()) break;
  }
  // A string, or flavour.getProperty("appId", "…")'s default (OwlView from
  // 0.0.1 until 2026-12-03).
  const std::regex application_id(
      R"re(\bapplicationId\b\s*=?\s*)re"
      R"re((?:flavour\.getProperty\(\s*["']appId["']\s*,\s*)?["']([\w.]+)["'])re");
  if (std::string app = first_group(gradle, application_id); !app.empty()) {
    return Packages{std::move(app), std::move(classes)};
  }
  if (std::regex_search(gradle, std::regex(R"(\bapplicationId\b)"))) {
    return std::unexpected(std::format(
        "{}: no OWL_APP_ID in {}, and the Gradle file's applicationId is no "
        "plain string to read",
        root.string(), kHeader));
  }
  // No applicationId at all: Gradle's id is the namespace.
  return Packages{classes, classes};
}

}  // namespace maestro
