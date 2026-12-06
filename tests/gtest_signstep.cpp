// SPDX-License-Identifier: BSD-3-Clause

// Signing an APK against a fake Runner (gmock): the key's files, apksigner's
// command on the phone and on the PC, and a failure (signing.py, in C++).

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
using testing::Invoke;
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
      "--out",
      "build/build-no-op/android-build/MediaPlayerApp-signed.apk",
      "build/build-no-op/android-build/build/outputs/apk/"
      "release/android-build-release-unsigned.apk"};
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
  EXPECT_EQ(debug[10],
            "build/build-debug/android-build/"
            "MediaPlayerApp-debug-signed.apk");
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
  write("build/build-debug/android-build/MediaPlayerApp-debug-signed.apk",
        std::string(2'500'000, 'a'));
  EXPECT_CALL(runner_, stream(_, _))
      .WillOnce(Invoke([](const Argv&, const OnLine& on_line) {
        on_line("signed\n");
        return std::expected<int, std::string>(0);
      }))
      .WillOnce(Invoke([](const Argv&, const OnLine&) {
        return std::expected<int, std::string>(1);
      }));
  std::ostringstream out;
  EXPECT_TRUE(step(kDebug).run(out));
  EXPECT_THAT(out.str(), HasSubstr("==> sign (debug key)\nsigned\n"));
  EXPECT_THAT(out.str(), HasSubstr("MediaPlayerApp-debug-signed.apk (2.5 MB"));
  EXPECT_THAT(out.str(), Not(HasSubstr("apksigner failed")));
  std::ostringstream again;
  EXPECT_FALSE(step(kDebug).run(again));
  EXPECT_THAT(again.str(), HasSubstr("maestro: apksigner failed\n"));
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
