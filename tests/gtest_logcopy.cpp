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
  // The clipboard's command, for the copy.
  Argv command() const {
    return {"timeout",
            "10",
            "native",
            "env",
            "PATH=/data/data/com.termux/files/usr/bin:/system/bin",
            "sh",
            "-c",
            "tail -c 300000 \"$1\" | termux-clipboard-set",
            "sh",
            (downloads_ / log_.filename()).string()};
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

}  // namespace
