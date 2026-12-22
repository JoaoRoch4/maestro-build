// SPDX-License-Identifier: BSD-3-Clause

// Copy log against a fake Runner: the file in Download, its text on the
// phone's clipboard, and what the window says of each.

#include <PCH.h>

#include "logcopy.h"
#include "process.h"

using maestro::Captured;
using maestro::LogCopy;
using maestro::PhoneAccess;
using maestro::Runner;
using testing::HasSubstr;
using testing::Not;
using testing::Return;
using testing::StrictMock;

namespace fs = std::filesystem;

namespace {

using Argv = std::vector<std::string>;

class FakeRunner : public Runner {
 public:
  MOCK_METHOD((std::expected<int, std::string>), run, (const Argv& argv),
              (override));
  MOCK_METHOD((std::expected<Captured, std::string>), capture,
              (const Argv& argv), (override));
  MOCK_METHOD(void, sleep, (int seconds), (override));
};

const PhoneAccess kContainer{.on_pc = false, .through_native = true};
const PhoneAccess kPc{.on_pc = true, .through_native = false};

class LogCopyTest : public testing::Test {
 protected:
  LogCopyTest()
      : folder_(fs::temp_directory_path() /
                std::format("maestro-logcopy-{}", getpid())),
        log_(folder_ / "logs" / "buildApk-android-max-20261222-041745.log"),
        downloads_(folder_ / "Download") {
    fs::remove_all(folder_);
    fs::create_directories(log_.parent_path());
  }
  ~LogCopyTest() override {
    std::error_code error;
    fs::remove_all(folder_, error);
  }

  void write(std::size_t bytes) const {
    std::ofstream(log_, std::ios::binary) << std::string(bytes, 'x');
  }
  // The clipboard's command, for the copy or another file of Download.
  Argv command(std::string_view part = "tail", std::string file = {}) const {
    return {"timeout",
            "10",
            "native",
            "env",
            "PATH=/data/data/com.termux/files/usr/bin:/system/bin",
            "sh",
            "-c",
            std::format("{} -c 300000 \"$1\" | termux-clipboard-set", part),
            "sh",
            (downloads_ / (file.empty() ? log_.filename().string() : file))
                .string()};
  }

  StrictMock<FakeRunner> runner_;
  fs::path folder_;
  fs::path log_;
  fs::path downloads_;
};

TEST_F(LogCopyTest, TheFileAndItsTextOnTheClipboard) {
  write(1000);
  EXPECT_CALL(runner_, capture(command())).WillOnce(Return(Captured{}));
  const std::string said = LogCopy(runner_, kContainer, downloads_).copy(log_);
  EXPECT_THAT(said, HasSubstr((downloads_ / log_.filename()).string()));
  EXPECT_THAT(said, HasSubstr("its text on the clipboard"));
  EXPECT_EQ(fs::file_size(downloads_ / log_.filename()), 1000U);
}

TEST_F(LogCopyTest, ALongLogSaysOnlyItsEndIsOnTheClipboard) {
  write(LogCopy::kClipboardBytes + 1);
  EXPECT_CALL(runner_, capture(command())).WillOnce(Return(Captured{}));
  EXPECT_THAT(LogCopy(runner_, kContainer, downloads_).copy(log_),
              HasSubstr("its last 300 KB on the clipboard"));
  // The file is whole all the same.
  EXPECT_EQ(fs::file_size(downloads_ / log_.filename()),
            LogCopy::kClipboardBytes + 1);
}

TEST_F(LogCopyTest, WithoutTermuxApiTheFileIsStillThere) {
  write(10);
  EXPECT_CALL(runner_, capture(command()))
      .WillOnce(Return(Captured{.code = 124, .out = ""}));
  const std::string said = LogCopy(runner_, kContainer, downloads_).copy(log_);
  EXPECT_THAT(said, HasSubstr("log copied"));
  EXPECT_THAT(said, HasSubstr("not on the clipboard"));
}

TEST_F(LogCopyTest, OnAPcTheFileAlone) {
  write(10);
  const std::string said = LogCopy(runner_, kPc, downloads_).copy(log_);
  EXPECT_THAT(said, HasSubstr("log copied"));
  EXPECT_THAT(said, Not(HasSubstr("clipboard")));
}

TEST_F(LogCopyTest, NoLogSaysWhyAndLeavesTheClipboard) {
  EXPECT_THAT(LogCopy(runner_, kContainer, downloads_).copy(log_),
              HasSubstr("log not copied"));
}

// A failed build's log as the steps write it: the lines before, ninja's
// block and what follows it.
constexpr std::string_view kBefore =
    "22/12/2026 04:18:18   0:33  -- Performing Test HAVE_X - Failed\n"
    "22/12/2026 04:19:00   1:15  a.cpp:3:1: warning: -Werror is on\n"
    "22/12/2026 04:19:01   1:16  maestro: a note\n";
constexpr std::string_view kBlock =
    "22/12/2026 04:20:00   2:15  FAILED: src/a.cpp.o\n"
    "22/12/2026 04:20:00   2:15  clang++ -c a.cpp\n"
    "22/12/2026 04:20:00   2:15  a.cpp:7:3: error: no member named 'x'\n"
    "\n"
    "22/12/2026 04:20:09   2:24  ninja: build stopped: subcommand failed.\n";

TEST_F(LogCopyTest, TheErrorFromItsBeginningToTheEnd) {
  std::ofstream(log_, std::ios::binary) << kBefore << kBlock;
  const std::string name = "buildApk-android-max-20261222-041745-error.log";
  EXPECT_CALL(runner_, capture(command("head", name)))
      .WillOnce(Return(Captured{}));
  const std::string said =
      LogCopy(runner_, kContainer, downloads_).copy_error(log_);
  EXPECT_THAT(said, HasSubstr("error copied"));
  EXPECT_THAT(said, HasSubstr("its text on the clipboard"));
  std::ifstream in(downloads_ / name, std::ios::binary);
  EXPECT_EQ(std::string(std::istreambuf_iterator<char>(in), {}), kBlock);
}

TEST_F(LogCopyTest, WhereEachToolsErrorBegins) {
  for (const std::string_view first :
       {"FAILED: src/a.cpp.o", "a.cpp:7:3: error: no x",
        "a.cpp:1:10: fatal error: 'x.h' file not found",
        "ld.lld: error: undefined symbol: x", "CMake Error at a.cmake:3:",
        "FAILURE: Build failed with an exception.", "e: file:///A.kt:3:1 no x",
        "error: building ffmpeg:arm64-android36 failed"}) {
    const std::string block =
        std::format("22/12/2026 04:20:00   2:15  {}\nmore\n", first);
    EXPECT_EQ(LogCopy::error_block(std::string(kBefore) + block), block);
  }
}

TEST_F(LogCopyTest, WithNoToolsErrorTheFirstLineThatTalksOfOne) {
  const std::string text =
      "22/12/2026 04:20:00   2:15  all well\n"
      "22/12/2026 04:20:01   2:16  maestro: the APK has no key\n"
      "22/12/2026 04:20:02   2:17  the end\n";
  EXPECT_EQ(LogCopy::error_block(text), text.substr(text.find('\n') + 1));
  EXPECT_EQ(LogCopy::error_block("22/12/2026 04:20:00   2:15  all well\n"),
            std::nullopt);
  EXPECT_EQ(LogCopy::error_block(""), std::nullopt);
}

TEST_F(LogCopyTest, NoErrorCopiesNothing) {
  write(10);
  EXPECT_EQ(LogCopy(runner_, kContainer, downloads_).copy_error(log_),
            "no error in the log");
  EXPECT_FALSE(fs::exists(downloads_));
}

}  // namespace
