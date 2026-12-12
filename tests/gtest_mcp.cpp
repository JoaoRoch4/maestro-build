// SPDX-License-Identifier: BSD-3-Clause

// `maestro mcp` against a fake Runner: the JSON-RPC messages, and each tool
// running maestro with the words a person would type.

#include <PCH.h>

#include "mcp.h"
#include "process.h"

using maestro::Captured;
using maestro::McpServer;
using maestro::Runner;
using testing::_;
using testing::ElementsAre;
using testing::HasSubstr;
using testing::Not;
using testing::Return;
using testing::StrictMock;

namespace fs = std::filesystem;

namespace {

using Argv = std::vector<std::string>;
using OnLine = std::function<void(std::string_view)>;

class FakeRunner : public Runner {
 public:
  MOCK_METHOD((std::expected<int, std::string>), run, (const Argv& argv),
              (override));
  MOCK_METHOD((std::expected<Captured, std::string>), capture,
              (const Argv& argv), (override));
  MOCK_METHOD((std::expected<int, std::string>), stream,
              (const Argv& argv, const OnLine& on_line), (override));
  MOCK_METHOD((std::expected<pid_t, std::string>), start, (const Argv& argv),
              (override));
  MOCK_METHOD(void, sleep, (int seconds), (override));
};

// A project folder of its own, the cwd while a test runs.
class McpTest : public testing::Test {
 protected:
  void SetUp() override {
    root_ = fs::temp_directory_path() /
            std::format(
                "maestro-mcp-{}-{}", ::getpid(),
                testing::UnitTest::GetInstance()->current_test_info()->name());
    fs::remove_all(root_);
    fs::create_directories(root_ / "logs");
    before_ = fs::current_path();
    fs::current_path(root_);
  }
  void TearDown() override {
    fs::current_path(before_);
    fs::remove_all(root_);
  }
  McpServer server() {
    return McpServer(
        runner_, "/bin/maestro",
        [this]() -> std::expected<fs::path, std::string> { return root_; });
  }
  static void write(const fs::path& file, std::string_view text) {
    std::ofstream(file, std::ios::binary) << text;
  }

  StrictMock<FakeRunner> runner_;
  fs::path root_;
  fs::path before_;
};

}  // namespace

TEST_F(McpTest, InitializeAnswersWithTheClientsVersion) {
  auto reply = server().handle(
      R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":)"
      R"({"protocolVersion":"2025-03-26","capabilities":{}}})");
  ASSERT_TRUE(reply.has_value());
  EXPECT_THAT(*reply, HasSubstr(R"("id":1)"));
  EXPECT_THAT(*reply, HasSubstr(R"("protocolVersion":"2025-03-26")"));
  EXPECT_THAT(*reply, HasSubstr(R"("tools":{})"));
  EXPECT_THAT(*reply, HasSubstr(R"("name":"maestro")"));
}

TEST_F(McpTest, NotificationsGetNoReply) {
  EXPECT_FALSE(server()
                   .handle(R"({"jsonrpc":"2.0","method":)"
                           R"("notifications/initialized"})")
                   .has_value());
}

TEST_F(McpTest, ErrorsKeepTheId) {
  auto unknown =
      server().handle(R"({"jsonrpc":"2.0","id":"a","method":"nope"})");
  ASSERT_TRUE(unknown.has_value());
  EXPECT_THAT(*unknown, HasSubstr(R"("id":"a")"));
  EXPECT_THAT(*unknown, HasSubstr("-32601"));
  auto garbage = server().handle("{not json");
  ASSERT_TRUE(garbage.has_value());
  EXPECT_THAT(*garbage, HasSubstr("-32700"));
}

TEST_F(McpTest, ToolsListIsJsonWithEveryTool) {
  auto reply =
      server().handle(R"({"jsonrpc":"2.0","id":2,"method":"tools/list"})");
  ASSERT_TRUE(reply.has_value());
  auto parsed = rfl::json::read<rfl::Generic>(*reply);
  ASSERT_TRUE(static_cast<bool>(parsed)) << *reply;
  for (std::string_view name : {"status", "build", "again", "log", "stop",
                                "unfreeze", "test", "project", "usage"}) {
    EXPECT_THAT(*reply, HasSubstr(std::format(R"("name":"{}")", name)));
  }
}

// MCP's stdio transport is one JSON-RPC message per line: a newline inside
// a reply cuts it there, and the client drops what it can't parse (a
// tools/list spread over lines loaded no tool, 2026-12-12).
TEST_F(McpTest, ServeWritesEachReplyOnOneLine) {
  std::istringstream in(
      R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{}})"
      "\n"
      R"({"jsonrpc":"2.0","method":"notifications/initialized"})"
      "\n"
      R"({"jsonrpc":"2.0","id":2,"method":"tools/list"})"
      "\n"
      R"({"jsonrpc":"2.0","id":3,"method":"tools/call",)"
      R"("params":{"name":"usage"}})"
      "\n");
  std::string out;
  EXPECT_EQ(server().serve(in, [&out](std::string_view text) { out += text; }),
            0);
  std::istringstream lines(out);
  std::vector<std::string> replies;
  for (std::string line; std::getline(lines, line);) replies.push_back(line);
  ASSERT_EQ(replies.size(), 3U) << out;
  for (std::size_t i = 0; i < replies.size(); ++i) {
    auto parsed = rfl::json::read<rfl::Generic>(replies[i]);
    EXPECT_TRUE(static_cast<bool>(parsed)) << replies[i];
    EXPECT_THAT(replies[i], HasSubstr(std::format(R"("id":{})", i + 1)));
  }
  EXPECT_THAT(replies[1], HasSubstr(R"("name":"usage")"));
}

TEST_F(McpTest, BuildRunsMaestroInTheBackground) {
  EXPECT_CALL(runner_,
              capture(ElementsAre("/bin/maestro", "B", "-x", "-D", "-B")))
      .WillOnce(
          Return(Captured{0, "\x1b[32mrunning in the background\x1b[0m"}));
  auto reply = server().handle(
      R"({"jsonrpc":"2.0","id":3,"method":"tools/call","params":)"
      R"({"name":"build","arguments":{"args":["-x","-D"]}}})");
  ASSERT_TRUE(reply.has_value());
  EXPECT_THAT(*reply, HasSubstr("running in the background"));
  EXPECT_THAT(*reply, Not(HasSubstr("\\u001b")));
  EXPECT_THAT(*reply, HasSubstr(R"("isError":false)"));
}

TEST_F(McpTest, BuildRefusesAnotherCommand) {
  auto answer = server().call("build", R"({"args":["-x","tail"]})");
  EXPECT_TRUE(answer.error);
  EXPECT_THAT(answer.text, HasSubstr("own tool"));
}

TEST_F(McpTest, AFailedMaestroIsAnError) {
  EXPECT_CALL(runner_, capture(ElementsAre("/bin/maestro", "stop")))
      .WillOnce(Return(Captured{1, "maestro: no run going on"}));
  auto answer = server().call("stop", "{}");
  EXPECT_TRUE(answer.error);
  EXPECT_EQ(answer.text, "maestro: no run going on");
}

TEST_F(McpTest, AgainUsesTheSavedWords) {
  write(root_ / ".maestro.yaml", "args:\n  - -x\n  - -n\n");
  EXPECT_CALL(runner_,
              capture(ElementsAre("/bin/maestro", "B", "-x", "-n", "-B")))
      .WillOnce(Return(Captured{0, "ok"}));
  EXPECT_FALSE(server().call("again", "{}").error);
}

TEST_F(McpTest, AgainWithoutABuild) {
  auto answer = server().call("again", "{}");
  EXPECT_TRUE(answer.error);
}

TEST_F(McpTest, LogFollowsWithTheOffset) {
  const fs::path log = root_ / "logs" / "buildApk-android-1.log";
  write(log, "one\ntwo\n");
  auto first = server().call("log", R"({"lines":1})");
  EXPECT_FALSE(first.error);
  EXPECT_THAT(first.text, HasSubstr("next_offset: 8"));
  EXPECT_THAT(first.text, HasSubstr("running: no"));
  EXPECT_THAT(first.text, HasSubstr("(1 earlier lines skipped)\ntwo\n"));
  std::ofstream(log, std::ios::app) << "three\n";
  auto second = server().call("log", R"({"offset":8})");
  EXPECT_THAT(second.text, HasSubstr("next_offset: 14\nthree\n"));
}

TEST_F(McpTest, ReadLogPartStartsOverPastTheEnd) {
  const fs::path log = root_ / "logs" / "x.log";
  write(log, "a\nb\n");
  EXPECT_EQ(maestro::read_log_part(log, 99, 10).lines,
            (std::vector<std::string>{"a", "b"}));
}

TEST_F(McpTest, TestsRunDetachedIntoTheirLog) {
  EXPECT_CALL(runner_, start(_))
      .WillOnce([](const Argv& argv) -> std::expected<pid_t, std::string> {
        EXPECT_EQ(argv.at(0), "sh");
        EXPECT_THAT(argv.at(2), HasSubstr("logs/mcp-test.log"));
        EXPECT_THAT(argv, ElementsAre("sh", "-c", _, "/bin/maestro", "-l", "-R",
                                      "tst_menu"));
        return 42;
      });
  EXPECT_FALSE(
      server().call("test", R"({"local":true,"only":"tst_menu"})").error);
  EXPECT_TRUE(server().call("test", R"({"only":"x"})").error);
}

TEST_F(McpTest, ProjectChangesThroughMaestro) {
  EXPECT_CALL(runner_, capture(ElementsAre("/bin/maestro", "change", "proj",
                                           "-C", "/p")))
      .WillOnce(Return(Captured{0, "the project is /p"}));
  EXPECT_FALSE(server().call("project", R"({"folder":"/p"})").error);
}

TEST_F(McpTest, StatusNamesTheProject) {
  auto answer = server().call("status", "{}");
  EXPECT_FALSE(answer.error);
  EXPECT_THAT(answer.text, HasSubstr("no run yet"));
}

TEST_F(McpTest, ServeAnswersLineByLine) {
  std::istringstream in(
      "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"ping\"}\n\n"
      "{\"jsonrpc\":\"2.0\",\"method\":\"notifications/initialized\"}\n");
  std::string out;
  EXPECT_EQ(server().serve(in, [&out](std::string_view text) { out += text; }),
            0);
  EXPECT_EQ(out, "{\"jsonrpc\":\"2.0\",\"id\":1,\"result\":{}}\n");
}
