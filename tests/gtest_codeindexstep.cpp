// SPDX-License-Identifier: BSD-3-Clause

// The code index after a build against a fake Runner (gmock): when it runs
// codeindex, with which arguments, and what it says of the answer.

#include <PCH.h>

#include "codeindexstep.h"
#include "process.h"
#include "target.h"

using maestro::Captured;
using maestro::CodeIndexStep;
using maestro::Runner;
using maestro::Target;
using testing::_;
using testing::Return;
using testing::StrictMock;

namespace {

namespace fs = std::filesystem;
using Argv = std::vector<std::string>;

class FakeRunner : public Runner {
 public:
  MOCK_METHOD((std::expected<int, std::string>), run, (const Argv& argv),
              (override));
  MOCK_METHOD((std::expected<Captured, std::string>), capture,
              (const Argv& argv), (override));
  MOCK_METHOD(void, sleep, (int seconds), (override));
};

std::expected<Captured, std::string> said(std::string out, int code = 0) {
  return Captured{.code = code, .out = std::move(out)};
}

// A project of its own under the system's temporary one, gone at the end.
class CodeIndexStepTest : public testing::Test {
 protected:
  CodeIndexStepTest()
      : path_(fs::temp_directory_path() /
              ("maestro-codeindex-" + std::to_string(getpid()))) {
    fs::remove_all(path_);
    fs::create_directories(path_);
  }
  ~CodeIndexStepTest() override {
    std::error_code error;
    fs::remove_all(path_, error);
  }

  // An empty file at relative, its folders made.
  void touch(const fs::path& relative) const {
    fs::create_directories((path_ / relative).parent_path());
    std::ofstream(path_ / relative) << "";
  }

  // What a ready project has: the binary, the database, the build's
  // compile database.
  void ready(std::string_view binary = CodeIndexStep::kPhoneBinary) const {
    touch(binary);
    touch(CodeIndexStep::kDatabase);
    touch("build/clangd/compile_commands.json");
  }

  fs::path path_;
  StrictMock<FakeRunner> runner_;
};

const Target kApk{"android", "build", "C++, QML, Gradle"};
const Target kTermux{"termux", "build-termux", "C++, QML"};
const Target kCloud{"android-ci-max", "build-cloud", "GitHub Actions", false,
                    ".debug",         "max"};

constexpr std::string_view kReport =
    R"({"units":180,"reparsed":3,"skipped":177,"symbols":412,"jobs":2,)"
    R"("seconds":14.25,"removed":[],"errors":[],"interrupted":false,)"
    R"("warnings":[]})";

TEST_F(CodeIndexStepTest, RunsOnTheBuildsFolderWithThePhonesBinary) {
  ready();
  const Argv argv = {(path_ / CodeIndexStep::kPhoneBinary).string(), "index",
                     "--build", "build"};
  EXPECT_CALL(runner_, capture(argv))
      .WillOnce(
          Return(said(std::format("[1/3] src/a.cpp 4.1 s\n{}\n", kReport))));
  CodeIndexStep step(runner_, path_, false);
  EXPECT_EQ(step.skip_reason(kApk), std::nullopt);
  EXPECT_EQ(step.run(kApk), "codeindex: 3 of 180 units read again in 14.2 s");
}

TEST_F(CodeIndexStepTest, ThePcsBinaryOnAPc) {
  ready(CodeIndexStep::kPcBinary);
  const Argv argv = {(path_ / CodeIndexStep::kPcBinary).string(), "index",
                     "--build", "build"};
  EXPECT_CALL(runner_, capture(argv))
      .WillOnce(Return(said(std::string(kReport))));
  CodeIndexStep(runner_, path_, true).run(kApk);
}

TEST_F(CodeIndexStepTest, NeverRunsWhereItCantHelp) {
  // StrictMock: any call fails the test.
  CodeIndexStep step(runner_, path_, false);
  EXPECT_EQ(step.run(kApk),
            "codeindex: not updated: codeindex not built "
            "(codeindex/build-termux/codeindex)");
  touch(CodeIndexStep::kPhoneBinary);
  // The first index is by hand.
  EXPECT_EQ(step.skip_reason(kApk),
            "no index yet: the first one is by hand (codeindex index)");
  touch(CodeIndexStep::kDatabase);
  EXPECT_EQ(step.skip_reason(kApk), "no build/clangd/compile_commands.json");
  touch("build/clangd/compile_commands.json");
  EXPECT_EQ(step.skip_reason(kTermux), "not an APK build");
  EXPECT_EQ(step.skip_reason(kCloud), "a cloud build");
}

TEST_F(CodeIndexStepTest, AFailureIsALineNotAnError) {
  ready();
  EXPECT_CALL(runner_, capture(_))
      .WillOnce(Return(std::unexpected(std::string("Permission denied"))));
  EXPECT_EQ(CodeIndexStep(runner_, path_, false).run(kApk),
            "codeindex: didn't start: Permission denied");
}

TEST(CodeIndexSummary, WhatItsOutputSays) {
  EXPECT_EQ(CodeIndexStep::summary(
                {0, R"({"units":180,"reparsed":0,"seconds":0.3,"errors":[]})"}),
            "codeindex: current (180 units)");
  EXPECT_EQ(CodeIndexStep::summary(
                {0, R"({"units":2,"reparsed":1,"seconds":1,"errors":)"
                    R"(["src/b.cpp:3: unknown type"]})"}),
            "codeindex: 1 of 2 units read again in 1.0 s; 1 errors, the "
            "first: src/b.cpp:3: unknown type");
  EXPECT_EQ(CodeIndexStep::summary({130, "[1/9] src/a.cpp 3.0 s\n"}),
            "codeindex: interrupted; the next run finishes it");
  EXPECT_EQ(CodeIndexStep::summary(
                {1,
                 "no build/clangd/compile_commands.json: configure and "
                 "build the app first\n"}),
            "codeindex: failed (exit 1): no build/clangd/compile_commands.json:"
            " configure and build the app first");
  EXPECT_EQ(CodeIndexStep::summary({0, "nothing\n"}),
            "codeindex: done (its report didn't read)");
}

}  // namespace
