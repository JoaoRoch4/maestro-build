// SPDX-License-Identifier: BSD-3-Clause

#include "buildlayout.h"

#include <PCH.h>

#include "target.h"

namespace maestro {

namespace fs = std::filesystem;

namespace {

// A character of a name (Python's \w, in ASCII) or a dash.
bool name_char(char c) {
  return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_' ||
         c == '-';
}

// What may come before a build dir's name: not part of a path or a name.
bool path_char(char c) { return name_char(c) || c == '.' || c == '/'; }

// What may come after it.
bool separator(char c) {
  return std::string_view("/\"',;:").contains(c) ||
         std::isspace(static_cast<unsigned char>(c)) != 0;
}

}  // namespace

BuildLayout::BuildLayout(fs::path root)
    : root_(std::move(root)), build_(root_ / kBuildRoot) {}

bool BuildLayout::old_everyday() const {
  std::error_code error;
  return fs::exists(build_ / "CMakeCache.txt", error) ||
         fs::exists(build_ / "build.ninja", error);
}

std::vector<fs::path> BuildLayout::old_dirs() const {
  std::vector<fs::path> found;
  std::error_code error;
  for (fs::directory_iterator entry(root_, error), end; !error && entry != end;
       entry.increment(error)) {
    const std::string name = entry->path().filename().string();
    if (!name.starts_with("build-")) continue;
    std::error_code kind;
    if (entry->is_symlink(kind) || !entry->is_directory(kind)) continue;
    found.push_back(entry->path());
  }
  std::ranges::sort(found);
  return found;
}

bool BuildLayout::needed() const {
  return old_everyday() || !old_dirs().empty();
}

std::vector<std::string> BuildLayout::migrate(std::ostream& out) {
  std::vector<std::string> moved;
  if (!needed()) return moved;
  if (old_everyday()) {
    // build/ -> build/build-no-op/, through a temporary name, since the new
    // folder is inside the old one.
    const fs::path parked = root_ / std::format(".{}-moving", kBuildRoot);
    fs::rename(build_, parked);
    fs::create_directory(build_);
    const fs::path target = build_ / kEverydayDir;
    fs::rename(parked, target);
    unconfigure(target);
    moved.push_back(std::format("{}/ -> {}/", kBuildRoot,
                                fs::relative(target, root_).string()));
  }
  fs::create_directories(build_);
  for (const fs::path& old : old_dirs()) {
    const fs::path target = build_ / old.filename();
    const std::string from = fs::relative(old, root_).string();
    const std::string to = fs::relative(target, root_).string();
    std::error_code error;
    if (fs::exists(target, error)) {
      out << std::format(
          "build layout: {}/ stays, {}/ is already there (delete one of "
          "them)\n",
          from, to);
      continue;
    }
    fs::rename(old, target);
    unconfigure(target);
    moved.push_back(std::format("{}/ -> {}/", from, to));
  }
  repoint();
  return moved;
}

std::string BuildLayout::repoint_text(std::string_view text) {
  constexpr std::string_view kName = "build";
  std::string result;
  std::size_t done = 0;
  for (std::size_t at = text.find(kName); at != std::string_view::npos;
       at = text.find(kName, at + 1)) {
    if (at < done) continue;
    if (at > 0 && path_char(text[at - 1])) continue;
    // The name runs over every name character after "build" (the regex's
    // greedy -[\w-]+), and only "build" alone or "build-<more>" count.
    std::size_t end = at + kName.size();
    while (end < text.size() && name_char(text[end])) ++end;
    const std::string_view rest =
        text.substr(at + kName.size(), end - at - kName.size());
    if (!rest.empty() && (rest.front() != '-' || rest.size() < 2)) continue;
    if (end < text.size() && !separator(text[end])) continue;
    result.append(text.substr(done, at - done));
    if (rest.empty()) {
      result += std::format("{}/{}", kBuildRoot, kEverydayDir);
    } else {
      result += std::format("{}/build{}", kBuildRoot, rest);
    }
    done = end;
  }
  result.append(text.substr(done));
  return result;
}

void BuildLayout::unconfigure(const fs::path& folder) {
  for (const std::string_view name : kConfigured) {
    std::error_code error;
    fs::remove_all(folder / name, error);
  }
}

void BuildLayout::repoint() const {
  std::error_code error;
  const fs::path qmlls = root_ / ".qmlls.ini";
  if (fs::is_regular_file(qmlls, error)) {
    std::ifstream in(qmlls, std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), {}};
    in.close();
    if (!text.contains(kEverydayDir)) {
      std::ofstream(qmlls, std::ios::binary | std::ios::trunc)
          << repoint_text(text);
    }
  }
  const fs::path link = root_ / "compile_commands.json";
  if (fs::is_symlink(link, error)) {
    const std::string old = fs::read_symlink(link, error).string();
    if (error) return;
    const std::string moved = std::format("{}/build-", kBuildRoot);
    if (!old.contains(kEverydayDir) && !old.contains(moved)) {
      fs::remove(link, error);
      fs::create_symlink(repoint_text(old), link, error);
    }
  }
}

}  // namespace maestro
