// SPDX-License-Identifier: BSD-3-Clause

// Aligning and signing an APK against a fake Runner (gmock): the key's files,
// zipalign's and apksigner's commands on the phone and on the PC, and each
// of the three failing (signing.py, in C++).

#include <PCH.h>

#include "process.h"
#include "signstep.h"
#include "target.h"

using maestro::Captured;
using maestro::Runner;
using maestro::SignStep;
using maestro::Target;
using maestro::target_named;
using testing::_;
using testing::HasSubstr;
using testing::Not;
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
  MOCK_METHOD(void, sleep, (int seconds), (override));
};

const Target kApk{"android", "build/build-no-op", "C++, QML, Gradle"};
const Target kDebug{"android-debug", "build/build-debug", "C++, QML, Gradle",
                    true};

class SignStepTest : public testing::Test {
 protected:
  SignStepTest()
      : root_(fs::temp_directory_path() /
              ("maestro-sign-" + std::to_string(getpid()))),
        home_((root_ / "home").string()) {
    fs::remove_all(root_);
    fs::create_directories(root_ / "home/.android");
  }
  ~SignStepTest() override {
    std::error_code error;
    fs::remove_all(root_, error);
  }

  void write(const fs::path& relative, std::string_view text = "x") const {
    fs::create_directories((root_ / relative).parent_path());
    std::ofstream(root_ / relative) << text;
  }
  SignStep step(const Target& target, bool on_pc = false,
                bool through_native = false) {
    return {runner_, root_, target, home_, on_pc, through_native};
  }

  fs::path root_;
  std::string home_;
  StrictMock<FakeRunner> runner_;
};

TEST_F(SignStepTest, TheReleaseKeyAndItsPasswordFile) {
  EXPECT_EQ(step(kApk).missing(), (Argv{home_ + "/.android/release.keystore",
                                        home_ + "/.android/release.pass"}));
  write("home/.android/release.keystore");
  EXPECT_EQ(step(kApk).missing(), Argv{home_ + "/.android/release.pass"});
  write("home/.android/release.pass");
  EXPECT_TRUE(step(kApk).missing().empty());
  // The debug key's password is on the command line: only its store.
  EXPECT_EQ(step(kDebug).missing(), Argv{home_ + "/.android/debug.keystore"});
}

TEST_F(SignStepTest, ApksignerWithTermuxsPathOrThePcs) {
  const Argv tail = {
      "apksigner",
      "sign",
      "--ks",
      home_ + "/.android/release.keystore",
      "--ks-key-alias",
      "release",
      "--ks-pass",
      "file:" + home_ + "/.android/release.pass",
      "--alignment-preserved",
      "--out",
      "build/build-no-op/android-build/MediaPlayerApp-signed.apk",
      "build/build-no-op/android-build/MediaPlayerApp-aligned.apk"};
  Argv phone = {"native", "env",
                "PATH=/data/data/com.termux/files/usr/bin:/system/bin"};
  phone.insert(phone.end(), tail.begin(), tail.end());
  EXPECT_EQ(step(kApk, false, true).command(), phone);
  Argv pc = {"env"};
  pc.insert(pc.end(), tail.begin(), tail.end());
  EXPECT_EQ(step(kApk, true).command(), pc);
  // The debuggable APK: Android's debug key, its well-known password.
  const Argv debug = step(kDebug, true).command();
  EXPECT_EQ(debug[6], "androiddebugkey");
  EXPECT_EQ(debug[8], "pass:android");
  EXPECT_EQ(debug[11],
            "build/build-debug/android-build/"
            "MediaPlayerApp-debug-signed.apk");
}

// The user, 2026-12-20: "faz o maestro alinhar o apk pra 16 4". zipalign -P
// 16 4 before apksigner (which keeps it), zipalign -c -P 16 4 after.
TEST_F(SignStepTest, ZipalignSixteenKbPagesAndFourBytes) {
  const std::string apks = "build/build-no-op/android-build/";
  const Argv align = {"zipalign",
                      "-P",
                      "16",
                      "-f",
                      "4",
                      apks +
                          "build/outputs/apk/release/"
                          "android-build-release-unsigned.apk",
                      apks + "MediaPlayerApp-aligned.apk"};
  const Argv check = {"zipalign", "-c", "-P",
                      "16",       "4",  apks + "MediaPlayerApp-signed.apk"};
  Argv phone = {"native", "env",
                "PATH=/data/data/com.termux/files/usr/bin:/system/bin"};
  Argv phone_align = phone;
  phone_align.insert(phone_align.end(), align.begin(), align.end());
  EXPECT_EQ(step(kApk, false, true).align_command(), phone_align);
  phone.insert(phone.end(), check.begin(), check.end());
  EXPECT_EQ(step(kApk, false, true).check_command(), phone);
  Argv pc = {"env"};
  pc.insert(pc.end(), check.begin(), check.end());
  EXPECT_EQ(step(kApk, true).check_command(), pc);
  // The debuggable APK: Gradle's debug APK, aligned beside the signed one.
  const Argv debug = step(kDebug, true).align_command();
  EXPECT_EQ(debug[6],
            "build/build-debug/android-build/build/outputs/apk/debug/"
            "android-build-debug.apk");
  EXPECT_EQ(debug[7],
            "build/build-debug/android-build/"
            "MediaPlayerApp-debug-aligned.apk");
}

TEST_F(SignStepTest, NoKeyNoApksigner) {
  std::ostringstream out;
  EXPECT_FALSE(step(kApk).run(out));  // StrictMock: nothing ran.
  EXPECT_THAT(out.str(), HasSubstr("==> sign\n"));
  EXPECT_THAT(out.str(),
              HasSubstr("no " + home_ + "/.android/release.keystore and no"));
}

TEST_F(SignStepTest, SignsOrSaysApksignerFailed) {
  write("home/.android/debug.keystore");
  const fs::path aligned =
      "build/build-debug/android-build/MediaPlayerApp-debug-aligned.apk";
  write("build/build-debug/android-build/MediaPlayerApp-debug-signed.apk",
        std::string(2'500'000, 'a'));
  // Each run's commands, in order: zipalign, apksigner, zipalign -c.
  std::vector<std::string> ran;
  const auto said = [&ran](std::string line, int code) {
    // gmock takes the callable as the action itself (Invoke() is deprecated).
    return [&ran, line, code](const Argv& argv, const OnLine& on_line) {
      // After env and the PATH: the program, then -c for the check.
      const auto tool = std::ranges::find_if(argv, [](const std::string& arg) {
        return arg == "zipalign" || arg == "apksigner";
      });
      const bool check = std::ranges::contains(argv, std::string("-c"));
      ran.push_back(tool == argv.end() ? std::string("none")
                                       : *tool + (check ? " -c" : ""));
      on_line(line);
      return std::expected<int, std::string>(code);
    };
  };
  EXPECT_CALL(runner_, stream(_, _))
      .WillOnce(said("aligned\n", 0))
      .WillOnce(said("signed\n", 0))
      .WillOnce(said("checked\n", 0))
      .WillOnce(said("", 0))
      .WillOnce(said("", 1))
      .WillOnce(said("", 0))
      .WillOnce(said("", 0))
      .WillOnce(said("Verification FAILED\n", 1));
  write(aligned);
  std::ostringstream out;
  EXPECT_TRUE(step(kDebug).run(out));
  EXPECT_EQ(ran,
            (std::vector<std::string>{"zipalign", "apksigner", "zipalign -c"}));
  EXPECT_THAT(out.str(),
              HasSubstr("==> sign (debug key)\naligned\nsigned\nchecked\n"));
  EXPECT_THAT(out.str(), HasSubstr("MediaPlayerApp-debug-signed.apk (2.5 MB"));
  EXPECT_THAT(out.str(), HasSubstr(", aligned 16 KB/4)"));
  EXPECT_THAT(out.str(), Not(HasSubstr("failed")));
  EXPECT_FALSE(fs::exists(root_ / aligned));  // Only the signed APK stays.
  // apksigner fails: no check after it.
  ran.clear();
  std::ostringstream again;
  EXPECT_FALSE(step(kDebug).run(again));
  EXPECT_EQ(ran, (std::vector<std::string>{"zipalign", "apksigner"}));
  EXPECT_THAT(again.str(), HasSubstr("maestro: apksigner failed\n"));
  // The signed APK isn't aligned: the step fails and says so.
  write(aligned);
  std::ostringstream badly;
  EXPECT_FALSE(step(kDebug).run(badly));
  EXPECT_THAT(
      badly.str(),
      HasSubstr("Verification FAILED\n\nmaestro: zipalign -c failed\n"));
  EXPECT_THAT(badly.str(), Not(HasSubstr("==> sign (debug key):")));
  EXPECT_TRUE(fs::exists(root_ / aligned));  // Kept to look at.
}

TEST(TargetNamedTest, CloudOnlyWhenAsked) {
  EXPECT_FALSE(target_named("android-ci-max").has_value());
  const auto cloud = target_named("android-ci-max", /*cloud=*/true);
  ASSERT_TRUE(cloud.has_value());
  EXPECT_EQ(cloud->build_dir, "build/build-cloud");
  EXPECT_EQ(target_named("pc-android", true)->preset, "pc-android");
}

// maestro step sign and install take every APK, the cloud's too: on
// 2026-12-06 `maestro -Ag` downloaded the three and then said "no APK with
// the preset android-ci-max", the step asking uses_gradle(), which a cloud
// target's "GitHub Actions" parts never are.
TEST(TargetNamedTest, TheCloudsApksAreSignedAndInstalledHere) {
  for (const std::string_view preset :
       {"android-ci-max", "android-ci-debug", "android-ci-relwithdebinfo"}) {
    const auto there = target_named(preset, /*cloud=*/true);
    ASSERT_TRUE(there.has_value()) << preset;
    EXPECT_TRUE(there->makes_apk()) << preset;
    EXPECT_FALSE(there->uses_gradle()) << preset;
  }
  EXPECT_TRUE(target_named("android-max")->makes_apk());
  EXPECT_TRUE(target_named("pc-android-debug")->makes_apk());
  EXPECT_FALSE(target_named("termux")->makes_apk());
  EXPECT_FALSE(target_named("termux-max", /*cloud=*/true)->makes_apk());
}

}  // namespace
