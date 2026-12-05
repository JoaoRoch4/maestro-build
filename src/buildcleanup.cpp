// SPDX-License-Identifier: BSD-3-Clause

#include "buildcleanup.h"

#include <PCH.h>

namespace maestro {

namespace fs = std::filesystem;

namespace {

// Megabytes as cleanup.py prints them (1e6, no decimals).
std::string megabytes(std::uintmax_t bytes) {
  return std::format("{:.0f} MB", static_cast<double>(bytes) / 1e6);
}

// Every entry of folder, sorted; none when it isn't a folder.
std::vector<fs::path> entries(const fs::path& folder) {
  std::vector<fs::path> found;
  std::error_code error;
  if (!fs::is_directory(folder, error)) return found;
  for (fs::directory_iterator entry(folder, error), end; !error && entry != end;
       entry.increment(error)) {
    found.push_back(entry->path());
  }
  std::ranges::sort(found);
  return found;
}

// The pid in a daemon log's name (daemon-<pid>.out.log), or nullopt.
std::optional<std::string> daemon_pid(const std::string& name) {
  constexpr std::string_view kStart = "daemon-";
  constexpr std::string_view kEnd = ".out.log";
  if (!name.starts_with(kStart) || !name.ends_with(kEnd)) return std::nullopt;
  std::string pid =
      name.substr(kStart.size(), name.size() - kStart.size() - kEnd.size());
  if (pid.empty() || !std::ranges::all_of(pid, [](unsigned char c) {
        return std::isdigit(c) != 0;
      })) {
    return std::nullopt;
  }
  return pid;
}

}  // namespace

BuildCleanup::BuildCleanup(std::vector<fs::path> vcpkg_roots,
                           fs::path gradle_home, fs::path proc)
    : vcpkg_roots_(std::move(vcpkg_roots)),
      gradle_home_(std::move(gradle_home)),
      proc_(std::move(proc)) {}

std::uintmax_t BuildCleanup::size_of(const fs::path& path) {
  std::error_code error;
  const fs::file_status status = fs::symlink_status(path, error);
  if (error) return 0;
  if (fs::is_symlink(status) || !fs::is_directory(status)) {
    // A link's own size, as lstat() gives it.
    struct stat info {};
    return ::lstat(path.c_str(), &info) == 0
               ? static_cast<std::uintmax_t>(info.st_size)
               : 0;
  }
  std::uintmax_t total = 0;
  // Links to folders are not followed (the default).
  for (fs::recursive_directory_iterator entry(path, error), end;
       !error && entry != end; entry.increment(error)) {
    std::error_code kind;
    if (entry->is_directory(kind) && !entry->is_symlink(kind)) continue;
    struct stat info {};
    if (::lstat(entry->path().c_str(), &info) == 0) {
      total += static_cast<std::uintmax_t>(info.st_size);
    }
  }
  return total;
}

std::pair<int, std::uintmax_t> BuildCleanup::empty(
    const std::vector<fs::path>& paths, std::ostream& out) {
  int count = 0;
  std::uintmax_t size = 0;
  for (const fs::path& path : paths) {
    const std::uintmax_t bytes = size_of(path);
    std::error_code error;
    // remove_all removes a link itself, never what it names.
    fs::remove_all(path, error);
    if (error) {
      out << std::format("  could not remove {}: {}\n", path.string(),
                         error.message());
      continue;
    }
    ++count;
    size += bytes;
  }
  return {count, size};
}

bool BuildCleanup::vcpkg_running() const {
  std::error_code error;
  for (fs::directory_iterator entry(proc_, error), end; !error && entry != end;
       entry.increment(error)) {
    const std::string name = entry->path().filename().string();
    if (name.empty() || !std::ranges::all_of(name, [](unsigned char c) {
          return std::isdigit(c) != 0;
        })) {
      continue;
    }
    std::ifstream file(entry->path() / "cmdline", std::ios::binary);
    if (!file) continue;
    std::string argv0;
    std::getline(file, argv0, '\0');
    if (fs::path(argv0).filename() == "vcpkg") return true;
  }
  return false;
}

bool BuildCleanup::stopped(const fs::path& log) const {
  const auto pid = daemon_pid(log.filename().string());
  std::error_code error;
  return pid && !fs::exists(proc_ / *pid, error);
}

std::uintmax_t BuildCleanup::run(std::ostream& out) const {
  std::uintmax_t freed = 0;
  if (vcpkg_running()) {
    out << "vcpkg: left as it is (a vcpkg is running, and its buildtrees/ "
           "and packages/ are shared)\n";
  } else {
    for (const fs::path& root : vcpkg_roots_) {
      for (const std::string_view name : kVcpkgLeftovers) {
        const fs::path folder = root / name;
        const auto [count, size] = empty(entries(folder), out);
        if (count > 0) {
          out << std::format("vcpkg: {}/ emptied, {} folder(s), {} ({})\n",
                             name, count, megabytes(size), folder.string());
        }
        freed += size;
      }
    }
  }
  // ~/.gradle/daemon/<version>/daemon-<pid>.out.log.
  std::vector<fs::path> logs;
  for (const fs::path& version : entries(gradle_home_ / "daemon")) {
    for (const fs::path& log : entries(version)) {
      if (stopped(log)) logs.push_back(log);
    }
  }
  const auto [count, size] = empty(logs, out);
  if (count > 0) {
    out << std::format("gradle: {} log(s) of stopped daemons, {}\n", count,
                       megabytes(size));
  }
  freed += size;
  out << (freed > 0 ? std::format("freed {}\n", megabytes(freed))
                    : std::string("nothing to remove\n"));
  return freed;
}

}  // namespace maestro
