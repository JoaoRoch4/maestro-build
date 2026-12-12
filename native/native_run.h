// SPDX-License-Identifier: BSD-3-Clause

// native's logic without the processes: paths, quoting, the job's script and
// what the outputs of tmux, adb and /proc say. Every function here is pure
// (find_tmux_socket only reads a folder), so tests/test_native.cpp checks
// them without Termux.

#ifndef MAESTRO_NATIVE_NATIVE_RUN_H_
#define MAESTRO_NATIVE_NATIVE_RUN_H_

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace maestro::native {

/** Termux's prefix, the same path inside the container and out. */
inline constexpr std::string_view kPrefix = "/data/data/com.termux/files/usr";

// The Fedora container's root as native Termux sees it. The OwlView's
// tools/termux/setup-termux.py passes the one proot-distro made
// (-DNATIVE_ROOTFS), since its layout changed between versions:
// containers/<distro>/rootfs, before that installed-rootfs/<distro>.
#ifndef NATIVE_ROOTFS
#define NATIVE_ROOTFS                                                       \
  "/data/data/com.termux/files/usr/var/lib/proot-distro/containers/fedora/" \
  "rootfs"
#endif
/** The container's root as native Termux sees it. */
inline constexpr std::string_view kRootfs = NATIVE_ROOTFS;

/** The native tmux session; Termux's shells start it (setup-termux.py). */
inline constexpr std::string_view kSession = "ibh";
/** What native says when that session isn't there. */
inline constexpr std::string_view kNoSession =
    "no native tmux session \"ibh\": open a Termux shell outside proot (its "
    "~/.zshrc or ~/.bashrc starts it)";

/** Whether this runs in native Termux: Fedora's release file is only in the
 * container. */
[[nodiscard]] bool is_native(
    const std::filesystem::path& release_file = "/etc/fedora-release");

/** A container path as native Termux sees it. Android's own trees (Termux's
 * prefix under `/data`, `/sdcard`, `/storage`, `/system`) are the same on
 * both sides. */
[[nodiscard]] std::string to_native_path(std::string_view path,
                                         std::string_view rootfs = kRootfs);

/** Each argument single-quoted for bash, separated by spaces. */
[[nodiscard]] std::string shell_quote(std::span<const std::string> args);

/** The native tmux server's socket under run_dir. A tmux run from the
 * container leaves its own `tmux-<uid>` folder there too, so this takes the
 * first (by name) that holds a socket. */
[[nodiscard]] std::optional<std::filesystem::path> find_tmux_socket(
    const std::filesystem::path& run_dir);

/** A job's id: the time in milliseconds and the pid, both in base 36. */
[[nodiscard]] std::string job_id(std::int64_t now_ms, std::int64_t pid);

/** The script the native window runs: it cds into native_cwd, runs args with
 * their output teed to `<base>.log`, and leaves the exit code in
 * `<base>.done` through a rename, so it is never read half-written. */
[[nodiscard]] std::string job_script(std::string_view native_cwd,
                                     std::span<const std::string> args,
                                     std::string_view base);

/** Whether tmux's stderr from a failed new-window means the session (or its
 * server) is missing; an empty message counts too. */
[[nodiscard]] bool is_no_session_error(std::string_view tmux_stderr);

/** Whether `tmux list-windows -F '#{window_name}'` lists window. */
[[nodiscard]] bool window_listed(std::string_view list_windows,
                                 std::string_view window);

/** The ports adbd listens on for wireless debugging, from the text of
 * `/proc/net/tcp6` and `/proc/net/tcp`: listening sockets (state 0A) owned by
 * uid 2000 on every interface (an all-zero address), ascending, once each. */
[[nodiscard]] std::vector<int> adbd_ports(std::string_view proc_net_tcp);

/** The serial of the first device `adb devices` lists as ready. */
[[nodiscard]] std::optional<std::string> connected_serial(
    std::string_view adb_devices);

/** The exit code written to `.done`; 1 when it doesn't parse. */
[[nodiscard]] int parse_exit_code(std::string_view text);

/** A TCP port from 1 to 65535, or nothing (the old `atoi` took "x" as 0). */
[[nodiscard]] std::optional<int> parse_port(std::string_view text);

}  // namespace maestro::native

#endif  // MAESTRO_NATIVE_NATIVE_RUN_H_
