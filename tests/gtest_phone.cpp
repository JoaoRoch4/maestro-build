// SPDX-License-Identifier: BSD-3-Clause

// The phone's side against a scripted Runner: Termux's commands, adb's
// serial in its order (a port, `native --adb`, mDNS, the prompt), the
// install by adb or rish, a key that isn't the installed app's, and the
// install step without adb nor Shizuku (py/steps/phone/'s, in C++).

#include <PCH.h>

#include "phone.h"
#include "process.h"

using maestro::Adb;
using maestro::Alerts;
using maestro::Captured;
using maestro::InstallRequest;
using maestro::InstallStep;
using maestro::Phone;
using maestro::PhoneAccess;
using maestro::PortScan;
using maestro::Runner;
using maestro::termux;
using testing::Contains;
using testing::ElementsAre;
using testing::HasSubstr;
using testing::Not;

namespace {

using Argv = std::vector<std::string>;
using OnLine = std::function<void(std::string_view)>;

const PhoneAccess kContainer{false, true};
const PhoneAccess kNative{false, false};
const PhoneAccess kPc{true, false};
const std::string kPath =
    "PATH=/data/data/com.termux/files/usr/bin:/system/bin";

std::string joined(const Argv& argv) {
  std::string line;
  for (const std::string& word : argv) line += (line.empty() ? "" : " ") + word;
  return line;
}

// Answers each command by its words (without capture()'s `timeout N`);
// what it hasn't been told fails with code 1. Records every command.
class ScriptedRunner : public Runner {
 public:
  std::map<std::string, std::vector<Captured>> answers;
  std::vector<std::string> ran;

  std::expected<int, std::string> run(const Argv& argv) override {
    return answer(argv).code;
  }
  std::expected<Captured, std::string> capture(const Argv& argv) override {
    // capture() always comes through `timeout N`.
    EXPECT_EQ(argv.at(0), "timeout");
    return answer(Argv(argv.begin() + 2, argv.end()));
  }
  std::expected<int, std::string> stream(const Argv& argv,
                                         const OnLine& on_line) override {
    const Captured said = answer(argv);
    for (auto line : std::views::split(said.out, '\n')) {
      if (!std::string_view(line).empty()) {
        on_line(std::string(std::string_view(line)) + "\n");
      }
    }
    return said.code;
  }
  void sleep(int) override { ++slept; }
  int slept = 0;

  bool ran_with(std::string_view part) const {
    return std::ranges::any_of(
        ran, [&](const std::string& line) { return line.contains(part); });
  }

 private:
  Captured answer(const Argv& argv) {
    const std::string line = joined(argv);
    ran.push_back(line);
    auto found = answers.find(line);
    if (found == answers.end() || found->second.empty()) return {1, ""};
    Captured said = found->second.front();
    if (found->second.size() > 1) found->second.erase(found->second.begin());
    return said;
  }
};

TEST(TermuxTest, NativeFromTheContainerEnvOnThePc) {
  EXPECT_EQ(termux(kContainer, {"am", "start"}),
            (Argv{"native", "env", kPath, "am", "start"}));
  EXPECT_EQ(termux(kNative, {"am"}), (Argv{"env", kPath, "am"}));
  EXPECT_EQ(termux(kPc, {"am"}), (Argv{"env", "am"}));
}

class AdbTest : public testing::Test {
 protected:
  // The phone's ports are scanned_ (never a real scan), and the memory is
  // memory_ (none unless a test sets it).
  Adb adb(PhoneAccess access, Adb::Ask ask = {}) {
    return Adb(
        runner_, access, alerts(access), out_, std::move(ask),
        [this] { return scanned_; }, memory_);
  }
  // A config file of the test's own, gone after it.
  void use_memory() {
    memory_ = std::filesystem::temp_directory_path() /
              std::format("maestro-adb-{}.yaml", getpid());
    std::filesystem::remove(memory_);
  }
  void TearDown() override {
    if (!memory_.empty()) std::filesystem::remove(memory_);
  }

  PortScan scanned_;
  std::filesystem::path memory_;
  Alerts& alerts(PhoneAccess access) {
    alerts_.emplace(runner_, access, out_);
    return *alerts_;
  }

  ScriptedRunner runner_;
  std::ostringstream out_;
  std::optional<Alerts> alerts_;
};

TEST_F(AdbTest, TheDevicesOnline) {
  runner_.answers["adb devices"] = {
      {0,
       "List of devices attached\n192.168.1.3:4321\tdevice\n"
       "emulator-5554\toffline\n"}};
  EXPECT_THAT(adb(kPc).connected(), ElementsAre("192.168.1.3:4321"));
}

TEST_F(AdbTest, NativeAdbsLastLineIsTheSerial) {
  runner_.answers["native --adb 4321"] = {
      {0, "connecting\n127.0.0.1:4321\n\n"}};
  EXPECT_EQ(adb(kContainer).connect("4321"), "127.0.0.1:4321");
  EXPECT_FALSE(adb(kContainer).connect().has_value());
}

TEST_F(AdbTest, OnThePcEachHostInTurn) {
  runner_.answers["adb devices"] = {{0, "List\n"},
                                    {0, "List\n100.91.24.11:5555\tdevice\n"}};
  EXPECT_EQ(adb(kPc).connect("5555"), "100.91.24.11:5555");
  EXPECT_TRUE(runner_.ran_with("adb connect 192.168.1.3:5555"));
  EXPECT_TRUE(runner_.ran_with("adb connect 100.91.24.11:5555"));
}

TEST_F(AdbTest, MdnsPortsThenItsServerGoes) {
  runner_.answers["adb -P 5038 mdns services"] = {
      {0, "List of discovered mdns services\n"},
      {0,
       "adb-XYZ\t_adb-tls-connect._tcp\t192.168.1.3:37123\n"
       "adb-XYZ\t_adb-tls-pairing._tcp\t192.168.1.3:40000\n"}};
  EXPECT_THAT(adb(kContainer).mdns_ports(), ElementsAre("37123"));
  EXPECT_EQ(runner_.slept, 1);
  EXPECT_EQ(runner_.ran.back(), "adb -P 5038 kill-server");
  // Natively adb is Termux's, without mDNS: not even asked.
  runner_.ran.clear();
  EXPECT_TRUE(adb(kNative).mdns_ports().empty());
  EXPECT_TRUE(runner_.ran.empty());
}

TEST_F(AdbTest, ThePromptLastThenTheAlert) {
  runner_.answers["native --adb 999"] = {{0, "127.0.0.1:999\n"}};
  bool asked = false;
  auto ask = [&asked]() -> std::optional<std::string> {
    asked = true;
    return " 999 \n";
  };
  EXPECT_EQ(adb(kContainer, ask).serial("", true), "127.0.0.1:999");
  EXPECT_TRUE(asked);
  EXPECT_TRUE(runner_.ran_with("APPLICATION_DEVELOPMENT_SETTINGS"));
  EXPECT_THAT(out_.str(), HasSubstr("Wireless debugging port"));
  // Without a prompt: nothing found, adb is down, said once.
  asked = false;
  Adb quiet = adb(kContainer, ask);
  EXPECT_FALSE(quiet.serial("", false).has_value());
  EXPECT_FALSE(quiet.serial("", false).has_value());
  EXPECT_FALSE(asked);
  EXPECT_EQ(std::ranges::count_if(runner_.ran,
                                  [](const std::string& line) {
                                    return line.contains("termux-tts-speak");
                                  }),
            1);
}

TEST_F(AdbTest, AGivenPortFirst) {
  runner_.answers["native --adb 4321"] = {{0, "127.0.0.1:4321\n"}};
  EXPECT_EQ(adb(kContainer).serial("4321", false), "127.0.0.1:4321");
  EXPECT_EQ(runner_.ran.size(), 1U);
}

TEST(AdbMessageTest, CnxnOutStlsBack) {
  const std::vector<std::byte> message = maestro::adb_connect_message();
  ASSERT_EQ(message.size(), 24U + 7U);
  // "CNXN", little-endian, and the payload "host::" with its NUL.
  EXPECT_EQ(std::to_integer<char>(message[0]), 'C');
  EXPECT_EQ(std::to_integer<char>(message[3]), 'N');
  EXPECT_EQ(std::to_integer<char>(message[24]), 'h');
  EXPECT_EQ(std::to_integer<char>(message.back()), '\0');
  // An answer is a known command and its complement.
  auto header = [](std::uint32_t command, std::uint32_t magic) {
    std::vector<std::byte> bytes(24);
    for (std::size_t i = 0; i < 4; ++i) {
      bytes[i] = static_cast<std::byte>((command >> (8 * i)) & 0xffU);
      bytes[20 + i] = static_cast<std::byte>((magic >> (8 * i)) & 0xffU);
    }
    return bytes;
  };
  constexpr std::uint32_t kStls = 0x534c5453;
  constexpr std::uint32_t kOkay = 0x59414b4f;
  EXPECT_TRUE(maestro::is_adbd_answer(header(kStls, ~kStls)));
  EXPECT_FALSE(maestro::is_adbd_answer(header(kStls, kStls)));
  EXPECT_FALSE(maestro::is_adbd_answer(header(kOkay, ~kOkay)));
  const std::vector<std::byte> stls = header(kStls, ~kStls);
  EXPECT_FALSE(maestro::is_adbd_answer(std::span(stls).first(20)));
}

// A server on 127.0.0.1 of the test's own: with answer, it replies to a
// CNXN as wireless debugging's adbd does (STLS); without, it never speaks.
class FakeAdbd {
 public:
  explicit FakeAdbd(bool answer) {
    listener_ = ::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    // bind() and getsockname() take the generic sockaddr.
    EXPECT_EQ(::bind(listener_, std::bit_cast<const sockaddr*>(&address),
                     sizeof(address)),
              0);
    socklen_t size = sizeof(address);
    ::getsockname(listener_, std::bit_cast<sockaddr*>(&address), &size);
    port_ = ntohs(address.sin_port);
    ::listen(listener_, 8);
    thread_ = std::jthread([this, answer](const std::stop_token& stop) {
      while (!stop.stop_requested()) {
        pollfd watched{.fd = listener_, .events = POLLIN, .revents = 0};
        if (::poll(&watched, 1, 50) != 1) continue;
        const int client = ::accept(listener_, nullptr, nullptr);
        if (client < 0) continue;
        std::array<std::byte, 31> got{};
        pollfd reading{.fd = client, .events = POLLIN, .revents = 0};
        if (answer && ::poll(&reading, 1, 500) == 1 &&
            ::recv(client, got.data(), got.size(), MSG_WAITALL) == 31) {
          constexpr std::uint32_t kStls = 0x534c5453;
          std::array<std::byte, 24> reply{};
          for (std::size_t i = 0; i < 4; ++i) {
            reply[i] = static_cast<std::byte>((kStls >> (8 * i)) & 0xffU);
            reply[20 + i] = static_cast<std::byte>((~kStls >> (8 * i)) & 0xffU);
          }
          ::send(client, reply.data(), reply.size(), MSG_NOSIGNAL);
        }
        ::close(client);
      }
    });
  }
  FakeAdbd(const FakeAdbd&) = delete;
  FakeAdbd& operator=(const FakeAdbd&) = delete;
  ~FakeAdbd() {
    thread_.request_stop();
    thread_.join();
    ::close(listener_);
  }
  int port() const { return port_; }

 private:
  int listener_ = -1;
  int port_ = 0;
  std::jthread thread_;
};

TEST(PortScanTest, AdbdKnownByItsAnswer) {
  const FakeAdbd adbd(/*answer=*/true);
  const FakeAdbd silent(/*answer=*/false);
  EXPECT_EQ(maestro::scan_ports(adbd.port(), adbd.port()),
            (PortScan{.open = {adbd.port()}, .adbd = {adbd.port()}}));
  EXPECT_EQ(maestro::scan_ports(silent.port(), silent.port()),
            (PortScan{.open = {silent.port()}, .adbd = {}}));
}

TEST_F(AdbTest, TheScannedPortConnectsAndIsRemembered) {
  use_memory();
  scanned_ = {.open = {38807, 41000}, .adbd = {38807}};
  runner_.answers["native --adb 38807"] = {{0, "127.0.0.1:38807\n"},
                                           {0, "127.0.0.1:38807\n"}};
  EXPECT_EQ(adb(kNative).serial("", false), "127.0.0.1:38807");
  EXPECT_THAT(out_.str(), HasSubstr("adbd answers on port 38807"));
  auto config = maestro::load_config(memory_);
  ASSERT_TRUE(config.has_value());
  EXPECT_EQ(config->adb.port, "38807");
  EXPECT_GT(config->adb.connected, 0);
  // The next run tries the remembered port first, before any scan.
  scanned_ = {};
  runner_.ran.clear();
  EXPECT_EQ(adb(kNative).serial("", false), "127.0.0.1:38807");
  EXPECT_THAT(runner_.ran, ElementsAre("native --adb 38807"));
}

TEST_F(AdbTest, AdbdThatRefusesTheKeyAsksForAPairing) {
  use_memory();
  maestro::Config config;
  config.adb = {.port = "39000",
                .connected = static_cast<std::int64_t>(std::time(nullptr)) -
                             (8 * 24 * 3600)};
  ASSERT_FALSE(maestro::save_config(memory_, config).has_value());
  scanned_ = {.open = {40000}, .adbd = {40000}};
  EXPECT_FALSE(adb(kNative).serial("", false).has_value());
  EXPECT_THAT(runner_.ran, Contains("native --adb 39000"));
  EXPECT_THAT(runner_.ran, Contains("native --adb 40000"));
  EXPECT_THAT(out_.str(), HasSubstr("maestro pair <code>"));
  EXPECT_THAT(out_.str(), HasSubstr("over 7 days ago"));
}

TEST_F(AdbTest, PairsOnTheOpenPortThatIsntAdbds) {
  scanned_ = {.open = {38807, 41000}, .adbd = {38807}};
  const std::string pair = "native env " + kPath + " adb pair ";
  runner_.answers[pair + "127.0.0.1:41000 123456"] = {
      {0, "Successfully paired to 127.0.0.1:41000 [guid=adb-x]\n"}};
  runner_.answers["native --adb 38807"] = {{0, "127.0.0.1:38807\n"}};
  EXPECT_TRUE(adb(kContainer).pair("123456", ""));
  EXPECT_THAT(runner_.ran, Not(Contains(pair + "127.0.0.1:38807 123456")));
  EXPECT_THAT(runner_.ran, Contains("native --adb 38807"));
  EXPECT_THAT(out_.str(), HasSubstr("Paired on 127.0.0.1:41000"));
  // A code that isn't six digits runs nothing.
  runner_.ran.clear();
  EXPECT_FALSE(adb(kContainer).pair("12ab", ""));
  EXPECT_TRUE(runner_.ran.empty());
}

class PhoneTest : public AdbTest {
 protected:
  Phone phone(const Adb& through, std::optional<std::string> serial) {
    return {runner_,
            kContainer,
            through,
            std::move(serial),
            "com.app.debug",
            "com.app.debug/com.app.PlayerActivity",
            out_};
  }
};

TEST_F(PhoneTest, InstallsByAdbAndSaysTheVersion) {
  const Adb through = adb(kContainer);
  const std::string adb_s = "native env " + kPath + " adb -s s:1 ";
  runner_.answers[adb_s + "install -r -g build/x.apk"] = {{0, "Success\n"}};
  runner_.answers[adb_s + "shell dumpsys package com.app.debug"] = {
      {0, "  versionName=0.0.12\n  other\n  lastUpdateTime=2026-12-05\n"}};
  EXPECT_TRUE(phone(through, "s:1").install("build/x.apk"));
  EXPECT_THAT(out_.str(), HasSubstr("==> install (adb, s:1)\nSuccess\n"));
  EXPECT_THAT(out_.str(),
              HasSubstr("versionName=0.0.12\nlastUpdateTime=2026-12-05\n"));
}

// The access that -g doesn't grant (the user, 2026-12-24): what the APK asks
// for, and only that.
TEST_F(PhoneTest, SwitchesOnTheSpecialAccessTheAppAsksFor) {
  const Adb through = adb(kContainer);
  const std::string adb_s = "native env " + kPath + " adb -s s:1 ";
  runner_.answers[adb_s + "install -r -g build/x.apk"] = {{0, "Success\n"}};
  runner_.answers[adb_s + "shell dumpsys package com.app.debug"] = {
      {0,
       "  requested permissions:\n"
       "    android.permission.MANAGE_EXTERNAL_STORAGE\n"
       "    android.permission.MANAGE_MEDIA\n"}};
  const std::string grants =
      adb_s +
      "shell for op in MANAGE_EXTERNAL_STORAGE MANAGE_MEDIA; do "
      "appops set --uid com.app.debug $op allow; "
      "appops set com.app.debug $op allow; "
      "appops get com.app.debug $op | grep -q allow && echo on $op; done";
  runner_.answers[grants] = {{0, "on MANAGE_EXTERNAL_STORAGE\n"}};
  EXPECT_TRUE(phone(through, "s:1").install("build/x.apk"));
  EXPECT_THAT(out_.str(),
              HasSubstr("special access on: MANAGE_EXTERNAL_STORAGE\n"));
  EXPECT_THAT(out_.str(), HasSubstr("didn't switch on MANAGE_MEDIA:"));
  EXPECT_FALSE(runner_.ran_with("WRITE_SETTINGS"));
}

TEST_F(PhoneTest, AnAppWithoutSpecialAccessIsLeftAlone) {
  const Adb through = adb(kContainer);
  const std::string adb_s = "native env " + kPath + " adb -s s:1 ";
  runner_.answers[adb_s + "install -r -g build/x.apk"] = {{0, "Success\n"}};
  runner_.answers[adb_s + "shell dumpsys package com.app.debug"] = {
      {0, "  versionName=0.0.12\n"}};
  EXPECT_TRUE(phone(through, "s:1").install("build/x.apk"));
  EXPECT_FALSE(runner_.ran_with("appops"));
}

TEST_F(PhoneTest, AnotherKeyIsNeverUninstalled) {
  const Adb through = adb(kContainer);
  runner_.answers["native env " + kPath + " adb -s s:1 install -r -g a.apk"] = {
      {1, "Failure [INSTALL_FAILED_UPDATE_INCOMPATIBLE: ...]\n"}};
  EXPECT_FALSE(phone(through, "s:1").install("a.apk"));
  EXPECT_THAT(out_.str(), HasSubstr("signed with another key"));
  EXPECT_FALSE(runner_.ran_with("uninstall"));
}

TEST_F(PhoneTest, OpensOnlyWithoutAnError) {
  const Adb through = adb(kContainer);
  const std::string am = "native env " + kPath +
                         " adb -s s:1 shell am start -n "
                         "com.app.debug/com.app.PlayerActivity";
  runner_.answers[am] = {{0, "Starting: Intent\n"},
                         {0, "Error: Activity class does not exist.\n"}};
  EXPECT_TRUE(phone(through, "s:1").open());
  EXPECT_FALSE(phone(through, "s:1").open());
  // Without adb, Termux's am.
  runner_.answers["native env " + kPath +
                  " am start -n com.app.debug/com.app.PlayerActivity"] = {
      {0, ""}};
  EXPECT_TRUE(phone(through, std::nullopt).open());
}

TEST_F(PhoneTest, TheLogWithoutTheSystemsChatter) {
  const Adb through = adb(kContainer);
  const std::string adb_s = "native env " + kPath + " adb -s s:1 ";
  runner_.answers[adb_s + "shell pidof com.app.debug"] = {{0, ""},
                                                          {0, "4242\n"}};
  runner_.answers[adb_s + "logcat --pid=4242 *:I"] = {
      {0, "I Qt: hello\nI HWUI: noise\n"}};
  EXPECT_TRUE(phone(through, "s:1").follow_log());
  EXPECT_THAT(out_.str(), HasSubstr("I Qt: hello\n"));
  EXPECT_THAT(out_.str(), Not(HasSubstr("HWUI")));
  EXPECT_FALSE(phone(through, std::nullopt).follow_log());
}

TEST(InstallStepTest, NoAdbNoShizukuNoInstaller) {
  ScriptedRunner runner;
  std::ostringstream out;
  InstallRequest request;
  request.prompt = false;
  EXPECT_FALSE(InstallStep(runner, kContainer, out, {}, {})
                   .run("a.apk", "com.app", "com.app/com.app.A", request));
  EXPECT_THAT(out.str(), HasSubstr("no adb and no Shizuku to install with"));
  EXPECT_TRUE(std::ranges::any_of(runner.ran, [](const std::string& line) {
    return line.contains("--id adb-wifi");
  }));
  EXPECT_THAT(runner.ran, Not(Contains(HasSubstr("pm install"))));
}

TEST(InstallStepTest, ConnectOnlyOrLogOnlyInstallNothing) {
  ScriptedRunner runner;
  runner.answers["native --adb"] = {{0, "127.0.0.1:5555\n"}};
  const std::string adb_s = "native env " + kPath + " adb -s 127.0.0.1:5555 ";
  runner.answers[adb_s + "shell pidof com.app"] = {{0, "7\n"}};
  runner.answers[adb_s + "logcat --pid=7 *:I"] = {{0, "I Qt: up\n"}};
  std::ostringstream out;
  InstallRequest request;
  request.connect_only = true;
  EXPECT_TRUE(InstallStep(runner, kContainer, out, {}, {})
                  .run("a.apk", "com.app", "com.app/com.app.A", request));
  request = {};
  request.log_only = true;
  EXPECT_TRUE(InstallStep(runner, kContainer, out, {}, {})
                  .run("a.apk", "com.app", "com.app/com.app.A", request));
  EXPECT_THAT(out.str(), HasSubstr("I Qt: up\n"));
  EXPECT_THAT(runner.ran, Not(Contains(HasSubstr("install"))));
}

}  // namespace
