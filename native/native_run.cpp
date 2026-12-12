// SPDX-License-Identifier: BSD-3-Clause

#include "native_run.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <system_error>

namespace maestro::native {

namespace {

std::string to_base36(std::int64_t n) {
  if (n <= 0) return "0";
  std::string out;
  for (; n > 0; n /= 36) {
    out.push_back("0123456789abcdefghijklmnopqrstuvwxyz"[n % 36]);
  }
  std::ranges::reverse(out);
  return out;
}

// The trees a container path shares with native Termux.
constexpr auto kSharedTrees = std::to_array<std::string_view>(
    {"/data", "/sdcard", "/storage", "/system"});

// What tmux says when there is no session or no server to talk to.
constexpr auto kNoSessionSigns =
    std::to_array<std::string_view>({"can't find session", "no server running",
                                     "error connecting", "no sessions"});

// The whitespace-separated fields of one line.
std::vector<std::string_view> fields(std::string_view line) {
  std::vector<std::string_view> out;
  std::size_t i = 0;
  while ((i = line.find_first_not_of(" \t\r", i)) != std::string_view::npos) {
    const std::size_t end = line.find_first_of(" \t\r", i);
    out.push_back(line.substr(i, end - i));
    if (end == std::string_view::npos) break;
    i = end;
  }
  return out;
}

// Calls f on each line of text.
template <typename F>
void for_each_line(std::string_view text, F f) {
  while (!text.empty()) {
    const std::size_t end = text.find('\n');
    f(text.substr(0, end));
    if (end == std::string_view::npos) break;
    text.remove_prefix(end + 1);
  }
}

std::string_view trimmed(std::string_view text) {
  const std::size_t first = text.find_first_not_of(" \t\r\n");
  if (first == std::string_view::npos) return {};
  const std::size_t last = text.find_last_not_of(" \t\r\n");
  return text.substr(first, last - first + 1);
}

// The whole of text as an int, or nothing.
std::optional<int> whole_int(std::string_view text, int base = 10) {
  int value = 0;
  const char* end = text.data() + text.size();
  const auto [stop, error] = std::from_chars(text.data(), end, value, base);
  if (text.empty() || error != std::errc() || stop != end) return std::nullopt;
  return value;
}

}  // namespace

bool is_native(const std::filesystem::path& release_file) {
  std::error_code error;
  return !std::filesystem::exists(release_file, error);
}

std::string to_native_path(std::string_view path, std::string_view rootfs) {
  const bool shared =
      std::ranges::any_of(kSharedTrees, [&](std::string_view tree) {
        return path.starts_with(tree) &&
               (path.size() == tree.size() || path[tree.size()] == '/');
      });
  return shared ? std::string(path) : std::string(rootfs) + std::string(path);
}

std::string shell_quote(std::span<const std::string> args) {
  std::string out;
  for (const std::string& arg : args) {
    if (!out.empty()) out.push_back(' ');
    out.push_back('\'');
    for (const char c : arg) {
      if (c == '\'') {
        out += "'\\''";
      } else {
        out.push_back(c);
      }
    }
    out.push_back('\'');
  }
  return out;
}

std::optional<std::filesystem::path> find_tmux_socket(
    const std::filesystem::path& run_dir) {
  std::error_code error;
  std::vector<std::filesystem::path> dirs;
  for (const auto& entry :
       std::filesystem::directory_iterator(run_dir, error)) {
    const std::string name = entry.path().filename().string();
    if (name.size() > 5 && name.starts_with("tmux-") &&
        std::ranges::all_of(name.substr(5),
                            [](char c) { return c >= '0' && c <= '9'; })) {
      dirs.push_back(entry.path());
    }
  }
  std::ranges::sort(dirs);
  for (const auto& dir : dirs) {
    const std::filesystem::path socket = dir / "default";
    if (std::filesystem::exists(socket, error)) return socket;
  }
  return std::nullopt;
}

std::string job_id(std::int64_t now_ms, std::int64_t pid) {
  return to_base36(now_ms) + to_base36(pid);
}

std::string job_script(std::string_view native_cwd,
                       std::span<const std::string> args,
                       std::string_view base) {
  const std::string b(base);
  const std::array cwd = {std::string(native_cwd)};
  return "cd " + shell_quote(cwd) + " || { echo 1 > " + b +
         ".done; exit 1; }\n" + "{ " + shell_quote(args) + "\n} 2>&1 | tee " +
         b + ".log\n" + "code=${PIPESTATUS[0]}\n" + "echo \"$code\" > " + b +
         ".tmp && mv " + b + ".tmp " + b + ".done\n";
}

bool is_no_session_error(std::string_view tmux_stderr) {
  if (trimmed(tmux_stderr).empty()) return true;
  return std::ranges::any_of(kNoSessionSigns, [&](std::string_view sign) {
    return tmux_stderr.find(sign) != std::string_view::npos;
  });
}

bool window_listed(std::string_view list_windows, std::string_view window) {
  bool listed = false;
  for_each_line(list_windows, [&](std::string_view line) {
    listed = listed || trimmed(line) == window;
  });
  return listed;
}

std::vector<int> adbd_ports(std::string_view proc_net_tcp) {
  std::vector<int> ports;
  for_each_line(proc_net_tcp, [&](std::string_view line) {
    const auto f = fields(line);
    if (f.size() < 8 || f[3] != "0A" || f[7] != "2000") return;
    const std::size_t colon = f[1].find(':');
    if (colon == std::string_view::npos) return;
    if (f[1].substr(0, colon).find_first_not_of('0') !=
        std::string_view::npos) {
      return;
    }
    if (const auto port = whole_int(f[1].substr(colon + 1), 16)) {
      ports.push_back(*port);
    }
  });
  std::ranges::sort(ports);
  const auto [first, last] = std::ranges::unique(ports);
  ports.erase(first, last);
  return ports;
}

std::optional<std::string> connected_serial(std::string_view adb_devices) {
  std::optional<std::string> serial;
  for_each_line(adb_devices, [&](std::string_view line) {
    const auto f = fields(line);
    if (!serial && f.size() >= 2 && f[1] == "device")
      serial = std::string(f[0]);
  });
  return serial;
}

int parse_exit_code(std::string_view text) {
  return whole_int(trimmed(text)).value_or(1);
}

std::optional<int> parse_port(std::string_view text) {
  const auto port = whole_int(trimmed(text));
  if (!port || *port < 1 || *port > 65535) return std::nullopt;
  return port;
}

}  // namespace maestro::native
