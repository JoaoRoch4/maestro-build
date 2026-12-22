// SPDX-License-Identifier: BSD-3-Clause

// The run's log: its name and start, the stamp on each line, the newest
// kept, and reading it as it grows (stamped.py's and runlog.py's tests, in
// C++).

#include <PCH.h>

#include "runlog.h"

using maestro::LogTail;
using maestro::RunLog;
using maestro::StampedBuf;

namespace fs = std::filesystem;

namespace {

class Folder {
 public:
  Folder()
      : path_(fs::temp_directory_path() /
              ("maestro-runlog-" + std::to_string(getpid()))) {
    fs::remove_all(path_);
    fs::create_directories(path_);
  }
  Folder(const Folder&) = delete;
  Folder& operator=(const Folder&) = delete;
  ~Folder() {
    std::error_code error;
    fs::remove_all(path_, error);
  }

  const fs::path& path() const { return path_; }

 private:
  fs::path path_;
};

// A local time as std::time_t.
std::time_t at(int year, int month, int day, int hour, int minute, int second) {
  std::tm parts{};
  parts.tm_year = year - 1900;
  parts.tm_mon = month - 1;
  parts.tm_mday = day;
  parts.tm_hour = hour;
  parts.tm_min = minute;
  parts.tm_sec = second;
  parts.tm_isdst = -1;
  return std::mktime(&parts);
}

}  // namespace

TEST_CASE("a run's log is named for its preset and start", "[runlog]") {
  const std::time_t when = at(2026, 12, 5, 6, 12, 1);
  const fs::path log = RunLog::name_for("logs", "android-max", when);
  CHECK(log == fs::path("logs/buildApk-android-max-20261205-061201.log"));
  // The worker counts from the same moment as the front.
  CHECK(RunLog::start_of(log) == when);
  CHECK_FALSE(RunLog::start_of("mine.log").has_value());
  CHECK_FALSE(RunLog::start_of("logs/buildApk-x-2026120-061201.log"));
  CHECK_FALSE(RunLog::start_of("logs/buildApk-x-20261205-061201.txt"));
}

TEST_CASE("each line starts with the date, the hour and the run's time",
          "[runlog]") {
  const std::time_t start = at(2026, 12, 5, 6, 0, 0);
  CHECK(RunLog::clock(start) == "05/12/2026 06:00:00");
  CHECK(RunLog::hour(start) == "06:00:00");
  CHECK(RunLog::day(start) == "05/12/2026");
  CHECK(RunLog::prefix(start + 42, start) == "05/12/2026 06:00:42   0:42  ");
  CHECK(RunLog::prefix(start + 3725, start) == "05/12/2026 07:02:05 1:02:05  ");
  // A clock that went back still says 0:00.
  CHECK(RunLog::prefix(start - 5, start) == "05/12/2026 05:59:55   0:00  ");
  // Past midnight, the next day.
  CHECK(RunLog::clock(at(2026, 12, 31, 23, 59, 59) + 1) ==
        "01/01/2027 00:00:00");
}

TEST_CASE("the hour moves with the online clock, the run's time doesn't",
          "[runlog]") {
  const std::time_t start = 1'000'000'000;
  const std::string before = RunLog::prefix(start + 42, start);
  // The internet an hour ahead (OnlineClock).
  RunLog::set_clock_offset(3600);
  const std::string after = RunLog::prefix(start + 42, start);
  const std::string later = RunLog::clock(start + 42);
  RunLog::set_clock_offset(0);
  CHECK(later == RunLog::clock(start + 42 + 3600));
  CHECK(after == later + "   0:42  ");
  CHECK(before.ends_with("   0:42  "));
  CHECK(before != after);
}

TEST_CASE("the stamp goes on lines with text, to every sink", "[runlog]") {
  const std::time_t start = at(2026, 12, 5, 6, 0, 0);
  std::time_t now = start + 1;
  std::ostringstream screen;
  std::ostringstream file;
  {
    StampedBuf stamped({&screen, &file}, start, [&now] { return now; });
    std::ostream out(&stamped);
    out << "==> build\n\n";
    now = start + 70;
    // A line written in pieces is stamped once, when it starts.
    out << "half";
    out.flush();
    now = start + 80;
    out << " and the rest\nlast";
  }
  const std::string want =
      "05/12/2026 06:00:01   0:01  ==> build\n"
      "\n"
      "05/12/2026 06:01:10   1:10  half and the rest\n"
      "05/12/2026 06:01:20   1:20  last";
  CHECK(screen.str() == want);
  CHECK(file.str() == want);
}

TEST_CASE("only the newest run logs stay", "[runlog]") {
  Folder logs;
  const auto now = fs::file_time_type::clock::now();
  for (int i = 0; i < 23; ++i) {
    const fs::path log =
        logs.path() / std::format("buildApk-android-{:02}.log", i);
    std::ofstream(log) << i;
    fs::last_write_time(log, now - std::chrono::minutes(30 - i));
  }
  std::ofstream(logs.path() / "other.log") << "kept";
  RunLog::prune(logs.path());
  CHECK_FALSE(fs::exists(logs.path() / "buildApk-android-00.log"));
  CHECK_FALSE(fs::exists(logs.path() / "buildApk-android-02.log"));
  CHECK(fs::exists(logs.path() / "buildApk-android-03.log"));
  CHECK(fs::exists(logs.path() / "buildApk-android-22.log"));
  CHECK(fs::exists(logs.path() / "other.log"));
}

TEST_CASE("a log is read as it grows, from an offset", "[runlog]") {
  Folder folder;
  const fs::path log = folder.path() / "run.log";
  std::ofstream(log) << "the front's\n";
  const std::uintmax_t offset = fs::file_size(log);
  LogTail tail(log, offset);
  CHECK(tail.lines().empty());
  {
    std::ofstream file(log, std::ios::app);
    file << "one\ntw";
  }
  CHECK(tail.lines() == std::vector<std::string>{"one\n"});
  {
    std::ofstream file(log, std::ios::app);
    file << "o\nthree";
  }
  CHECK(tail.lines() == std::vector<std::string>{"two\n"});
  CHECK(tail.rest() == std::vector<std::string>{"three"});
  CHECK(tail.rest().empty());
}

TEST_CASE("a log is copied whole, over an earlier copy", "[runlog]") {
  const Folder folder;
  const fs::path log =
      folder.path() / "buildApk-android-max-20261222-041745.log";
  const fs::path downloads = folder.path() / "shared" / "Download";
  const auto read = [](const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), {});
  };
  // Longer than one read of the stream, and with no newline at its end.
  std::string text(200'000, 'x');
  text += "\nlast line";
  std::ofstream(log, std::ios::binary) << text;
  const auto copy = RunLog::copy_to(log, downloads);
  REQUIRE(copy.has_value());
  CHECK(*copy == downloads / log.filename());
  CHECK(read(*copy) == text);
  // Shorter now: nothing of the first copy is left. Empty: a copy too.
  for (const std::string_view next : {"short\n", ""}) {
    std::ofstream(log, std::ios::binary | std::ios::trunc) << next;
    REQUIRE(RunLog::copy_to(log, downloads).has_value());
    CHECK(read(*copy) == next);
  }
  // No log, and a folder that is a file: why, not a copy.
  CHECK_FALSE(
      RunLog::copy_to(folder.path() / "none.log", downloads).has_value());
  CHECK_FALSE(RunLog::copy_to(log, log).has_value());
}
