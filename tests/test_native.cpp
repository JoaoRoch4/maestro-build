// SPDX-License-Identifier: BSD-3-Clause

// native's logic (native/native_run.h): paths, quoting, the job's script and
// reading what tmux, adb and /proc print. native itself runs only on the
// phone; these run anywhere.

#include <PCH.h>

#include "native_run.h"

namespace native = maestro::native;
namespace fs = std::filesystem;

TEST_CASE("a container path goes through the rootfs, Android's own don't",
          "[native]") {
  constexpr std::string_view kRoot = "/rootfs";
  CHECK(native::to_native_path("/root/projects/OwlView", kRoot) ==
        "/rootfs/root/projects/OwlView");
  CHECK(native::to_native_path("/data/data/com.termux/files/home", kRoot) ==
        "/data/data/com.termux/files/home");
  CHECK(native::to_native_path("/sdcard", kRoot) == "/sdcard");
  CHECK(native::to_native_path("/storage/emulated/0/Download", kRoot) ==
        "/storage/emulated/0/Download");
  // Only whole names: /database isn't /data.
  CHECK(native::to_native_path("/database", kRoot) == "/rootfs/database");
  CHECK(native::to_native_path("/systemd", kRoot) == "/rootfs/systemd");
}

TEST_CASE("every argument is single-quoted, quotes included", "[native]") {
  const std::vector<std::string> args = {"echo", "it's", "a b", ""};
  CHECK(native::shell_quote(args) == "'echo' 'it'\\''s' 'a b' ''");
  CHECK(native::shell_quote({}).empty());
}

TEST_CASE("the job's script cds, tees the log and renames .done", "[native]") {
  const std::vector<std::string> args = {"cmake", "--build", "build dir"};
  const std::string script =
      native::job_script("/x/my project", args, "/tmp/native-run/j1");
  CHECK(script ==
        "cd '/x/my project' || { echo 1 > /tmp/native-run/j1.done; exit 1; }\n"
        "{ 'cmake' '--build' 'build dir'\n} 2>&1 | tee /tmp/native-run/j1.log\n"
        "code=${PIPESTATUS[0]}\n"
        "echo \"$code\" > /tmp/native-run/j1.tmp && mv /tmp/native-run/j1.tmp "
        "/tmp/native-run/j1.done\n");
}

TEST_CASE("a job's id is the time and the pid in base 36", "[native]") {
  CHECK(native::job_id(0, 0) == "00");
  CHECK(native::job_id(36, 35) == "10z");
  CHECK(native::job_id(1733961600000, 12345) ==
        native::job_id(1733961600000, 12345));
  CHECK(native::job_id(1, 2) != native::job_id(2, 1));
}

TEST_CASE("tmux's missing session or server is recognized", "[native]") {
  CHECK(native::is_no_session_error(""));
  CHECK(native::is_no_session_error(" \n"));
  CHECK(native::is_no_session_error("can't find session: ibh"));
  CHECK(native::is_no_session_error("no server running on /x/default"));
  CHECK(native::is_no_session_error("error connecting to /x (No such file)"));
  CHECK_FALSE(
      native::is_no_session_error("create window failed: index in use"));
}

TEST_CASE("a window is listed only by its whole name", "[native]") {
  constexpr std::string_view kList = "zsh\nnr-abc\nserver\n";
  CHECK(native::window_listed(kList, "nr-abc"));
  CHECK_FALSE(native::window_listed(kList, "nr-ab"));
  CHECK_FALSE(native::window_listed("", "nr-abc"));
  CHECK(native::window_listed("nr-abc", "nr-abc"));
}

TEST_CASE("adbd's wireless ports come from /proc/net/tcp", "[native]") {
  // Header, adbd (uid 2000) listening on every interface, a duplicate, one
  // on localhost only, one of another uid and an established one.
  const std::string text =
      "  sl  local_address rem_address   st tx_queue rx_queue tr tm->when "
      "retrnsmt   uid  timeout inode\n"
      "   0: 00000000000000000000000000000000:A1B2 "
      "00000000000000000000000000000000:0000 0A 00000000:00000000 00:00000000 "
      "00000000  2000        0 1 1\n"
      "   1: 00000000:A1B2 00000000:0000 0A 00000000:00000000 00:00000000 "
      "00000000  2000        0 2 1\n"
      "   2: 0100007F:1F90 00000000:0000 0A 00000000:00000000 00:00000000 "
      "00000000  2000        0 3 1\n"
      "   3: 00000000:2710 00000000:0000 0A 00000000:00000000 00:00000000 "
      "00000000 10307        0 4 1\n"
      "   4: 00000000:9C40 0100007F:D431 01 00000000:00000000 00:00000000 "
      "00000000  2000        0 5 1\n"
      "   5: 00000000:9C41 00000000:0000 0A 00000000:00000000 00:00000000 "
      "00000000  2000        0 6 1\n";
  CHECK(native::adbd_ports(text) == std::vector<int>{0x9C41, 0xA1B2});
  CHECK(native::adbd_ports("").empty());
}

TEST_CASE("the first ready device is the serial", "[native]") {
  CHECK(native::connected_serial("List of devices attached\n"
                                 "127.0.0.1:40001\toffline\n"
                                 "127.0.0.1:40002\tdevice\n"
                                 "127.0.0.1:40003\tdevice\n") ==
        "127.0.0.1:40002");
  CHECK_FALSE(native::connected_serial("List of devices attached\n\n"));
}

TEST_CASE("the exit code parses, anything else is 1", "[native]") {
  CHECK(native::parse_exit_code("0\n") == 0);
  CHECK(native::parse_exit_code("130 \n") == 130);
  CHECK(native::parse_exit_code("") == 1);
  CHECK(native::parse_exit_code("x") == 1);
  CHECK(native::parse_exit_code("2x") == 1);
}

TEST_CASE("a port is 1 to 65535, nothing else", "[native]") {
  CHECK(native::parse_port("37099") == 37099);
  CHECK(native::parse_port(" 5555\n") == 5555);
  CHECK_FALSE(native::parse_port("0"));
  CHECK_FALSE(native::parse_port("65536"));
  CHECK_FALSE(native::parse_port("x"));
  CHECK_FALSE(native::parse_port("12ab"));
  CHECK_FALSE(native::parse_port(""));
}

TEST_CASE("the tmux socket is the first tmux-<uid> folder with one",
          "[native]") {
  const fs::path run = fs::temp_directory_path() /
                       ("maestro-native-" + std::to_string(getpid()));
  fs::remove_all(run);
  fs::create_directories(run / "tmux-0");  // the container's, no socket
  fs::create_directories(run / "tmux-10307");
  fs::create_directories(run / "tmux-abc");  // not a uid
  std::ofstream(run / "tmux-10307" / "default").put('x');
  std::ofstream(run / "tmux-abc" / "default").put('x');
  CHECK(native::find_tmux_socket(run) == run / "tmux-10307" / "default");
  CHECK_FALSE(native::find_tmux_socket(run / "missing"));
  fs::remove_all(run);
}

TEST_CASE("native knows the container by Fedora's release file", "[native]") {
  CHECK(native::is_native("/no/such/release-file"));
  const fs::path release =
      fs::temp_directory_path() /
      ("maestro-native-release-" + std::to_string(getpid()));
  std::ofstream(release).put('x');
  CHECK_FALSE(native::is_native(release));
  fs::remove(release);
}
