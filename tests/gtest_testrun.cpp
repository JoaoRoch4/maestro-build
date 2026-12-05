// SPDX-License-Identifier: BSD-3-Clause

// `maestro test` against a fake Runner (gmock): the git and gh commands it
// runs, in order, and what it makes of their answers. GoogleTest with gmock
// beside Catch2 (the user, 2026-12-01: the commands that run git, gh and the
// steps, tested against a fake runner).

#include <PCH.h>

#include "commands.h"
#include "process.h"
#include "testrun.h"
#include "ui.h"

using maestro::Captured;
using maestro::CloudRun;
using maestro::Runner;
using maestro::RunTests;
using maestro::ScriptedUi;
using maestro::TestRun;
using maestro::TestWhere;
using testing::_;
using testing::ElementsAre;
using testing::HasSubstr;
using testing::InSequence;
using testing::NiceMock;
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

const std::string kSha = "0123456789abcdef0123456789abcdef01234567";
const std::string kOther = "fedcba9876543210fedcba9876543210fedcba98";

Argv list_runs(const std::string& commit) {
  return {"gh",
          "run",
          "list",
          "--workflow",
          "tests.yml",
          "--commit",
          commit,
          "--limit",
          "10",
          "--json",
          "databaseId,status,conclusion,url",
          "--jq",
          ".[] | [.databaseId, .status, .conclusion, .url] | @tsv"};
}

Argv view_run(const std::string& id) {
  return {"gh",     "run",
          "view",   id,
          "--json", "databaseId,status,conclusion,url",
          "--jq",   "[.databaseId, .status, .conclusion, .url] | @tsv"};
}

// git's answers for a branch whose HEAD is head and GitHub's is remote.
void on_branch(FakeRunner& runner, const std::string& head,
               const std::string& remote) {
  EXPECT_CALL(runner, capture(Argv{"git", "rev-parse", "--abbrev-ref", "HEAD"}))
      .WillOnce(Return(said("feature\n")));
  EXPECT_CALL(runner, capture(Argv{"git", "fetch", "-q", "origin", "feature"}))
      .WillOnce(Return(said("")));
  EXPECT_CALL(runner, capture(Argv{"git", "rev-parse", "origin/feature"}))
      .WillOnce(Return(said(remote + "\n")));
  EXPECT_CALL(runner, capture(Argv{"git", "rev-parse", "HEAD"}))
      .WillOnce(Return(said(head + "\n")));
}

bool any_line_has(const ScriptedUi& ui, std::string_view text) {
  return std::ranges::any_of(ui.lines(), [text](const std::string& line) {
    return line.contains(text);
  });
}

// A folder of its own under the temp dir, removed with it.
class Scratch {
 public:
  explicit Scratch(std::string_view name)
      : root_(fs::temp_directory_path() /
              std::format("maestro-gtest-{}-{}", name, ::getpid())) {
    fs::remove_all(root_);
    fs::create_directories(root_);
  }
  ~Scratch() {
    std::error_code error;
    fs::remove_all(root_, error);
  }
  Scratch(const Scratch&) = delete;
  Scratch& operator=(const Scratch&) = delete;

  const fs::path& root() const { return root_; }

 private:
  fs::path root_;
};

}  // namespace

TEST(TestRunParse, ReadsGhsTabSeparatedLines) {
  EXPECT_THAT(TestRun::parse_runs("12\tcompleted\tsuccess\thttps://x/12\n"
                                  "13\tin_progress\t\thttps://x/13\r\n"
                                  "\n"
                                  "not a run\n"),
              ElementsAre(CloudRun{.id = "12",
                                   .status = "completed",
                                   .conclusion = "success",
                                   .url = "https://x/12"},
                          CloudRun{.id = "13",
                                   .status = "in_progress",
                                   .conclusion = "",
                                   .url = "https://x/13"}));
  EXPECT_TRUE(TestRun::parse_runs("").empty());
}

TEST(TestRunCloud, FollowsTheBranchsRunToItsEnd) {
  StrictMock<FakeRunner> runner;
  ScriptedUi ui;
  on_branch(runner, kSha, kSha);
  {
    InSequence order;
    EXPECT_CALL(runner, capture(list_runs(kSha)))
        .WillOnce(Return(said("7\tqueued\t\thttps://gh/7\n")));
    EXPECT_CALL(runner, sleep(TestRun::kPollSeconds));
    EXPECT_CALL(runner, capture(view_run("7")))
        .WillOnce(Return(said("7\tin_progress\t\thttps://gh/7\n")));
    EXPECT_CALL(runner, sleep(TestRun::kPollSeconds));
    EXPECT_CALL(runner, capture(view_run("7")))
        .WillOnce(Return(said("7\tcompleted\tsuccess\thttps://gh/7\n")));
  }
  EXPECT_EQ(TestRun(runner, ui, /*termux=*/true).run(RunTests{}), 0);
  // The spinner's text while it waited, then the result.
  EXPECT_TRUE(any_line_has(ui, "status: test: Tests run 7, queued"));
  EXPECT_TRUE(any_line_has(ui, "status: test: Tests run 7, in_progress"));
  EXPECT_TRUE(any_line_has(ui, "the Tests passed (https://gh/7)"));
  EXPECT_FALSE(any_line_has(ui, "push to test yours"));
}

TEST(TestRunCloud, ARunDoneWellIsTheAnswerAtOnce) {
  StrictMock<FakeRunner> runner;
  ScriptedUi ui;
  on_branch(runner, kSha, kSha);
  // A failed run of the commit doesn't count; the one that passed does.
  EXPECT_CALL(runner, capture(list_runs(kSha)))
      .WillOnce(Return(said("9\tcompleted\tfailure\thttps://gh/9\n"
                            "8\tcompleted\tsuccess\thttps://gh/8\n")));
  EXPECT_CALL(runner, sleep(_)).Times(0);
  EXPECT_EQ(TestRun(runner, ui, true).run(RunTests{}), 0);
  EXPECT_TRUE(any_line_has(ui, "Tests run 8 of feature 0123456"));
}

TEST(TestRunCloud, StartsARunWhenNoneWillDo) {
  StrictMock<FakeRunner> runner;
  ScriptedUi ui;
  // HEAD isn't GitHub's: the cloud tests GitHub's, and says so.
  on_branch(runner, kOther, kSha);
  {
    InSequence order;
    EXPECT_CALL(runner, capture(list_runs(kSha)))
        .WillOnce(Return(said("5\tcompleted\tcancelled\thttps://gh/5\n")));
    EXPECT_CALL(runner, capture(Argv{"gh", "workflow", "run", "tests.yml",
                                     "--ref", "feature"}))
        .WillOnce(Return(said("")));
    // Not listed yet, then listed.
    EXPECT_CALL(runner, sleep(3));
    EXPECT_CALL(runner, capture(list_runs(kSha)))
        .WillOnce(Return(said("5\tcompleted\tcancelled\thttps://gh/5\n")));
    EXPECT_CALL(runner, sleep(3));
    EXPECT_CALL(runner, capture(list_runs(kSha)))
        .WillOnce(Return(said("6\tqueued\t\thttps://gh/6\n"
                              "5\tcompleted\tcancelled\thttps://gh/5\n")));
    EXPECT_CALL(runner, sleep(TestRun::kPollSeconds));
    EXPECT_CALL(runner, capture(view_run("6")))
        .WillOnce(Return(said("6\tcompleted\tfailure\thttps://gh/6\n")));
  }
  EXPECT_EQ(TestRun(runner, ui, true).run(RunTests{}), 1);
  EXPECT_TRUE(any_line_has(ui, "push to test yours"));
  EXPECT_TRUE(any_line_has(ui, "ended in failure: gh run view 6 --log-failed"));
}

TEST(TestRunCloud, ABranchGitHubDoesntHaveIsRefused) {
  StrictMock<FakeRunner> runner;
  ScriptedUi ui;
  EXPECT_CALL(runner, capture(Argv{"git", "rev-parse", "--abbrev-ref", "HEAD"}))
      .WillOnce(Return(said("feature\n")));
  EXPECT_CALL(runner, capture(Argv{"git", "fetch", "-q", "origin", "feature"}))
      .WillOnce(Return(said("fatal: couldn't find remote ref", 128)));
  EXPECT_CALL(runner, capture(Argv{"git", "rev-parse", "origin/feature"}))
      .WillOnce(Return(said("fatal: bad revision", 128)));
  EXPECT_EQ(TestRun(runner, ui, true).run(RunTests{}), 2);
}

TEST(TestRunCloud, ADetachedHeadIsRefused) {
  StrictMock<FakeRunner> runner;
  ScriptedUi ui;
  EXPECT_CALL(runner, capture(Argv{"git", "rev-parse", "--abbrev-ref", "HEAD"}))
      .WillOnce(Return(said("HEAD\n")));
  EXPECT_EQ(TestRun(runner, ui, true).run(RunTests{}), 2);
}

TEST(TestRunLocal, ConfiguresBuildsAndRunsCtestInTests) {
  Scratch project("local");
  fs::create_directories(project.root() / "tests");
  std::ofstream(project.root() / "tests" / "CMakePresets.json") << "{}\n";
  const std::string tests = (project.root() / "tests").string();

  StrictMock<FakeRunner> runner;
  ScriptedUi ui;
  {
    InSequence order;
    EXPECT_CALL(runner,
                run(Argv{"env", "-C", tests, "cmake", "--preset", "termux"}))
        .WillOnce(Return(0));
    EXPECT_CALL(runner, run(Argv{"env", "-C", tests, "cmake", "--build",
                                 "--preset", "termux"}))
        .WillOnce(Return(0));
    EXPECT_CALL(runner, run(Argv{"env", "-C", tests, "ctest", "--preset",
                                 "termux", "-R", "playlist"}))
        .WillOnce(Return(0));
  }
  const RunTests command{.where = TestWhere::kLocal, .only = "playlist"};
  EXPECT_EQ(TestRun(runner, ui, true, project.root()).run(command), 0);
  // Each program had the terminal to itself: no spinner over its output.
  EXPECT_EQ(ui.handed_over(), 3);
  EXPECT_TRUE(any_line_has(ui, "test: ctest --preset termux -R playlist"));
}

TEST(TestRunLocal, StopsAtTheFirstStepThatFails) {
  Scratch project("fails");
  fs::create_directories(project.root() / "tests");
  std::ofstream(project.root() / "tests" / "CMakePresets.json") << "{}\n";

  NiceMock<FakeRunner> runner;
  ScriptedUi ui;
  EXPECT_CALL(runner, run(_)).WillOnce(Return(0)).WillOnce(Return(1));
  const RunTests command{.where = TestWhere::kLocal, .only = std::nullopt};
  EXPECT_EQ(TestRun(runner, ui, true, project.root()).run(command), 1);
}

TEST(TestRunLocal, OnlyOnTermuxAndWithTestsPresets) {
  Scratch project("refused");
  StrictMock<FakeRunner> runner;
  ScriptedUi ui;
  const RunTests command{.where = TestWhere::kLocal, .only = std::nullopt};
  // A PC: tests/ has no preset for it.
  EXPECT_EQ(TestRun(runner, ui, /*termux=*/false, project.root()).run(command),
            2);
  // No tests/CMakePresets.json.
  EXPECT_EQ(TestRun(runner, ui, true, project.root()).run(command), 2);
}
