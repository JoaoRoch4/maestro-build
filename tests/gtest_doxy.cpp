// SPDX-License-Identifier: BSD-3-Clause

// maestro doxy: the newest Doxygen HTML found, the host started and
// recorded, Firefox opened on it, and the host stopped, against a fake
// Runner and fake hooks (no process is started or signaled).

#include <PCH.h>

#include "doxyhost.h"
#include "process.h"

using maestro::Captured;
using maestro::DoxyHost;
using maestro::PhoneAccess;
using maestro::Runner;
using testing::_;
using testing::HasSubstr;
using testing::Return;
using testing::StrictMock;

namespace {

namespace fs = std::filesystem;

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
  MOCK_METHOD(std::optional<int>, exited, (pid_t pid), (override));
  MOCK_METHOD(void, sleep, (int seconds), (override));
};

const PhoneAccess kTermux{false, false};
constexpr pid_t kHostPid = 4242;
const std::string kTermuxPath =
    "PATH=/data/data/com.termux/files/usr/bin:/system/bin";

// What the fake hooks see: whether something answers on the port, which
// pid is a host, and the signals sent. The hooks are plain function
// pointers, so they read these.
struct World {
  bool answering = false;
  // answers() turns true after this many calls (the host starting).
  int answers_after = -1;
  int asked = 0;
  pid_t host = 0;
  std::vector<pid_t> stopped;
};
World g_world;

DoxyHost::Hooks fake_hooks() {
  return {
      .answers =
          [](int /*port*/) {
            ++g_world.asked;
            if (g_world.answers_after >= 0 &&
                g_world.asked > g_world.answers_after) {
              g_world.answering = true;
            }
            return g_world.answering;
          },
      .cmdline_of =
          [](pid_t pid) {
            using std::string_literals::operator""s;
            return pid == g_world.host
                       ? "/home/.local/bin/maestro\0doxy\0host\0/p\0"s
                       : "/bin/sh\0"s;
          },
      .stop =
          [](pid_t pid) {
            g_world.stopped.push_back(pid);
            // The signal ends it: its cmdline goes.
            if (pid == g_world.host) g_world.host = 0;
            return true;
          },
  };
}

class DoxyTest : public testing::Test {
 protected:
  DoxyTest()
      : project_(fs::temp_directory_path() /
                 ("maestro-doxy-" + std::to_string(getpid()))) {
    fs::remove_all(project_);
    fs::create_directories(project_);
    g_world = World{};
  }
  ~DoxyTest() override {
    std::error_code error;
    fs::remove_all(project_, error);
  }

  // build/<folder>/doc/html/index.html, written at an hour of its own.
  fs::path html(std::string_view folder, int minutes_ago) {
    const fs::path dir = project_ / "build" / folder / "doc" / "html";
    fs::create_directories(dir);
    std::ofstream(dir / "index.html") << "<html></html>\n";
    fs::last_write_time(
        dir / "index.html",
        fs::file_time_type::clock::now() - std::chrono::minutes(minutes_ago));
    return dir;
  }

  DoxyHost host(Runner& runner) {
    return {runner, kTermux,     project_, "/home/.local/bin/maestro",
            out_,   fake_hooks()};
  }

  // Termux's am, opening Firefox on the host's page.
  static Argv firefox() {
    return {"timeout",
            "30",
            "env",
            kTermuxPath,
            "am",
            "start",
            "-a",
            "android.intent.action.VIEW",
            "-d",
            "http://127.0.0.1:8750/index.html",
            "org.mozilla.firefox"};
  }

  std::optional<pid_t> recorded() const {
    std::ifstream file(DoxyHost::pid_file(project_));
    pid_t pid = 0;
    if (!(file >> pid)) return std::nullopt;
    return pid;
  }

  fs::path project_;
  std::ostringstream out_;
};

TEST(DoxyHostTest, AHostsCmdlineHasDoxyHostInARow) {
  using std::string_literals::operator""s;
  EXPECT_TRUE(DoxyHost::is_host("maestro\0doxy\0host\0/p\0"s));
  EXPECT_FALSE(DoxyHost::is_host("maestro\0doxy\0close\0"s));
  EXPECT_FALSE(DoxyHost::is_host("maestro\0B\0-d\0"s));
  EXPECT_FALSE(DoxyHost::is_host(""));
}

TEST_F(DoxyTest, TheNewestHtmlIsServed) {
  EXPECT_FALSE(DoxyHost::newest_html(project_).has_value());
  html("build-max", 30);
  const fs::path newer = html("build-no-op", 5);
  // A build folder without HTML doesn't count.
  fs::create_directories(project_ / "build" / "build-debug");
  EXPECT_EQ(DoxyHost::newest_html(project_), newer);
}

TEST_F(DoxyTest, OpenStartsTheHostRecordsItAndOpensFirefox) {
  const fs::path served = html("build-no-op", 1);
  StrictMock<FakeRunner> runner;
  // Free before; the host answers on the second look after it started.
  g_world.answers_after = 2;
  EXPECT_CALL(runner, start(Argv{"/home/.local/bin/maestro", "doxy", "host",
                                 served.string()}))
      .WillOnce(Return(kHostPid));
  EXPECT_CALL(runner, exited(kHostPid)).WillRepeatedly(Return(std::nullopt));
  EXPECT_CALL(runner, capture(firefox()))
      .WillOnce(Return(Captured{0, "Starting: Intent { act=VIEW }"}));
  EXPECT_TRUE(host(runner).open());
  EXPECT_EQ(recorded(), kHostPid);
  EXPECT_THAT(out_.str(), HasSubstr("serving " + served.string()));
  EXPECT_THAT(out_.str(), HasSubstr("maestro doxy close stops it"));
}

TEST_F(DoxyTest, OpenWithTheHostUpOnlyOpensFirefox) {
  html("build-no-op", 1);
  fs::create_directories(project_ / "logs");
  std::ofstream(DoxyHost::pid_file(project_)) << kHostPid << '\n';
  g_world.host = kHostPid;
  StrictMock<FakeRunner> runner;
  EXPECT_CALL(runner, capture(firefox()))
      .WillOnce(Return(Captured{0, "Starting: Intent"}));
  EXPECT_TRUE(host(runner).open());
  EXPECT_THAT(out_.str(), HasSubstr("already serving"));
}

TEST_F(DoxyTest, OpenWithoutHtmlSaysHowToMakeIt) {
  StrictMock<FakeRunner> runner;
  EXPECT_FALSE(host(runner).open());
  EXPECT_THAT(out_.str(), HasSubstr("maestro B -d makes it"));
}

TEST_F(DoxyTest, APortTakenBySomethingElseStartsNothing) {
  html("build-no-op", 1);
  g_world.answering = true;
  StrictMock<FakeRunner> runner;
  EXPECT_FALSE(host(runner).open());
  EXPECT_THAT(out_.str(), HasSubstr("port 8750 is taken"));
  EXPECT_FALSE(recorded().has_value());
}

TEST_F(DoxyTest, AHostThatEndsAtOnceIsAnError) {
  html("build-no-op", 1);
  StrictMock<FakeRunner> runner;
  EXPECT_CALL(runner, start(_)).WillOnce(Return(kHostPid));
  EXPECT_CALL(runner, exited(kHostPid)).WillOnce(Return(1));
  EXPECT_FALSE(host(runner).open());
  EXPECT_THAT(out_.str(), HasSubstr("the host ended at once (code 1)"));
  EXPECT_FALSE(recorded().has_value());
}

TEST_F(DoxyTest, CloseStopsTheRecordedHost) {
  fs::create_directories(project_ / "logs");
  std::ofstream(DoxyHost::pid_file(project_)) << kHostPid << '\n';
  g_world.host = kHostPid;
  StrictMock<FakeRunner> runner;
  EXPECT_TRUE(host(runner).close());
  EXPECT_EQ(g_world.stopped, std::vector<pid_t>{kHostPid});
  EXPECT_FALSE(fs::exists(DoxyHost::pid_file(project_)));
  EXPECT_THAT(out_.str(), HasSubstr("the host stopped"));
}

TEST_F(DoxyTest, ClosePassesOverAPidThatIsNoLongerAHost) {
  // The host ended; its pid is another program's now: never signaled.
  fs::create_directories(project_ / "logs");
  std::ofstream(DoxyHost::pid_file(project_)) << kHostPid << '\n';
  StrictMock<FakeRunner> runner;
  EXPECT_TRUE(host(runner).close());
  EXPECT_TRUE(g_world.stopped.empty());
  EXPECT_FALSE(fs::exists(DoxyHost::pid_file(project_)));
  EXPECT_THAT(out_.str(), HasSubstr("no host running"));
}

}  // namespace
