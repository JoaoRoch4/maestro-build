// SPDX-License-Identifier: BSD-3-Clause

#include "selfbuild.h"

namespace maestro {

namespace fs = std::filesystem;

SelfBuild::SelfBuild(Runner& runner, PhoneAccess access, SelfPreset preset,
                     fs::path source, fs::path self, std::ostream& out)
    : runner_(runner),
      access_(access),
      preset_(preset),
      source_(std::move(source)),
      self_(std::move(self)),
      out_(out) {}

fs::path SelfBuild::log_path(std::time_t now) const {
  std::tm local{};
  localtime_r(&now, &local);
  std::array<char, 32> stamp{};
  const std::size_t size =
      std::strftime(stamp.data(), stamp.size(), "%Y%m%d-%H%M%S", &local);
  return source_ / "logs" /
         std::format("self-{}.log", std::string_view(stamp.data(), size));
}

int SelfBuild::run(const fs::path& log) {
  std::error_code error;
  fs::create_directories(log.parent_path(), error);
  std::ofstream file(log);
  // Each line on the terminal and in the log, as it comes.
  auto say = [&](std::string_view line) {
    out_ << line << std::flush;
    file << line << std::flush;
  };
  const fs::path build = source_ / preset_.build_dir;
  const std::string jobs = std::to_string(kJobs);
  // One step: its command shown, its lines said, its exit code.
  auto step = [&](std::vector<std::string> argv) {
    std::string shown;
    for (const std::string& word : argv) {
      shown += (shown.empty() ? "" : " ") + word;
    }
    say(std::format("== {}\n", shown));
    const auto code = runner_.stream(
        preset_.in_termux ? termux(access_, std::move(argv)) : std::move(argv),
        say);
    if (!code) {
      say(std::format("({})\n", code.error()));
      return 127;
    }
    return *code;
  };

  int code = 0;
  if (!fs::exists(build / "CMakeCache.txt", error)) {
    code = step({"env", "-C", source_.string(), "cmake", "--preset",
                 std::string(preset_.name)});
  }
  if (code == 0) code = step({"cmake", "--build", build.string(), "-j", jobs});
  if (code == 0) {
    code = step({"ctest", "--test-dir", build.string(), "-j", jobs});
  }
  if (code == 0) {
    // The running binary renamed out of the install's way (a rename works
    // while it runs, a write doesn't); the build folder's own is the one
    // the install copies, so it stays.
    const fs::path aside = self_.string() + ".old";
    const fs::path relative = self_.lexically_relative(build);
    const bool in_build = !relative.empty() && *relative.begin() != "..";
    bool moved = false;
    if (!in_build && fs::is_regular_file(self_, error)) {
      fs::rename(self_, aside, error);
      moved = !error;
    }
    code = step({"cmake", "--install", build.string()});
    if (moved) {
      if (code == 0 && fs::exists(self_, error)) {
        fs::remove(aside, error);
      } else {
        fs::rename(aside, self_, error);
        if (code == 0) {
          say(std::format("(the install didn't write {}: it stays)\n",
                          self_.string()));
        }
      }
    }
  }
  say(std::format("== exit {}\n", code));
  return code;
}

}  // namespace maestro
