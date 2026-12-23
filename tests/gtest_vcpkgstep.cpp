// SPDX-License-Identifier: BSD-3-Clause

// The vcpkg step against a fake Runner (gmock): its plan from the presets,
// the command it runs, when it skips, and the stamp (cmakebuild.py's
// vcpkg_install() and VcpkgInputsTest, in C++).

#include <PCH.h>

#include "jobs.h"
#include "presets.h"
#include "process.h"
#include "vcpkgstep.h"

using maestro::Captured;
using maestro::Presets;
using maestro::Runner;
using maestro::VcpkgStep;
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

std::optional<std::string> no_env(const std::string& /*name*/) {
  return std::nullopt;
}

// A project and a vcpkg of their own, gone at the end.
class VcpkgStepTest : public testing::Test {
 protected:
  VcpkgStepTest()
      : base_(fs::temp_directory_path() /
              ("maestro-vcpkg-" + std::to_string(getpid()))),
        project_(base_ / "project"),
        vcpkg_(base_ / "vcpkg") {
    fs::remove_all(base_);
    touch(project_ / "vcpkg.json");
    touch(vcpkg_ / "vcpkg");
    touch(vcpkg_ / "triplets/community/arm64-android.cmake");
    touch(project_ / "triplets/arm64-termux.cmake");
    write(project_ / "CMakePresets.json", std::format(R"({{
      "version": 8,
      "configurePresets": [
        {{"name": "android", "binaryDir": "${{sourceDir}}/build/build-no-op",
         "environment": {{"ANDROID_NDK": "/ndk"}},
         "cacheVariables": {{
           "CMAKE_TOOLCHAIN_FILE": "{}/scripts/buildsystems/vcpkg.cmake",
           "VCPKG_TARGET_TRIPLET": "arm64-android",
           "VCPKG_HOST_TRIPLET": "arm64-termux",
           "VCPKG_OVERLAY_TRIPLETS": "${{sourceDir}}/triplets",
           "VCPKG_OVERLAY_PORTS": "${{sourceDir}}/ports"}}}},
        {{"name": "odd", "inherits": "android",
         "cacheVariables": {{"VCPKG_TARGET_TRIPLET": "nowhere"}}}},
        {{"name": "plain", "binaryDir": "${{sourceDir}}/build/x"}}
      ]}})",
                                                      vcpkg_.string()));
  }
  ~VcpkgStepTest() override {
    std::error_code error;
    fs::remove_all(base_, error);
  }

  static void write(const fs::path& path, std::string_view text) {
    fs::create_directories(path.parent_path());
    std::ofstream(path) << text;
  }
  static void touch(const fs::path& path) { write(path, ""); }

  Presets presets() const { return Presets::read(project_).value(); }

  fs::path base_;
  fs::path project_;
  fs::path vcpkg_;
  StrictMock<FakeRunner> runner_;
};

TEST_F(VcpkgStepTest, PlansFromThePresetAndRunsVcpkgInstall) {
  const Presets read = presets();
  VcpkgStep step(runner_, project_, read, /*on_phone=*/true,
                 /*through_native=*/false);
  const auto plan = step.plan("android", no_env);
  ASSERT_TRUE(plan) << plan.error();
  const fs::path installed = project_ / "build/build-no-op/vcpkg_installed";
  EXPECT_EQ(plan->installed, installed);
  EXPECT_EQ(
      step.command(*plan, 3),
      (Argv{"env", std::string(VcpkgStep::kTermuxPath), "ANDROID_NDK=/ndk",
            "VCPKG_MAX_CONCURRENCY=3", (vcpkg_ / "vcpkg").string(), "install",
            "--vcpkg-root=" + vcpkg_.string(), "--triplet=arm64-android",
            "--host-triplet=arm64-termux",
            "--overlay-triplets=" + (project_ / "triplets").string(),
            "--overlay-ports=" + (project_ / "ports").string(),
            "--x-wait-for-lock", "--clean-buildtrees-after-build",
            "--clean-packages-after-build",
            "--x-install-root=" + installed.string()}));
  EXPECT_CALL(runner_, run(step.command(*plan, 3))).WillOnce(Return(0));
  std::ostringstream out;
  EXPECT_EQ(step.run("android", no_env, 3, out), 0);
  EXPECT_TRUE(out.str().contains("==> vcpkg (arm64-android)"));
  EXPECT_TRUE(fs::exists(installed / VcpkgStep::kStamp));
  // Now current: no second install.
  std::ostringstream again;
  EXPECT_EQ(step.run("android", no_env, 3, again), 0);
  EXPECT_TRUE(again.str().contains("vcpkg: installed"));
}

TEST_F(VcpkgStepTest, ANewPortMakesItStaleAgain) {
  const Presets read = presets();
  VcpkgStep step(runner_, project_, read, false, false);
  const auto plan = step.plan("android", no_env).value();
  touch(plan.installed / VcpkgStep::kStamp);
  EXPECT_TRUE(step.current(plan));
  touch(project_ / "ports/curl/portfile.cmake");
  // A file newer than the stamp, as the clock moves on.
  fs::last_write_time(project_ / "ports/curl/portfile.cmake",
                      fs::file_time_type::clock::now() + std::chrono::hours(1));
  EXPECT_FALSE(step.current(plan));
}

TEST_F(VcpkgStepTest, EveryOverlayPortAndTripletCounts) {
  touch(project_ / "ports/ffmpeg/0060-new.patch");
  touch(project_ / "ports/curl/portfile.cmake");
  const Presets read = presets();
  std::set<std::string> inputs;
  for (const fs::path& path :
       VcpkgStep(runner_, project_, read, false, false).inputs()) {
    inputs.insert(fs::relative(path, project_).string());
  }
  // A new port or patch is a new file, a removed one changes its folder:
  // both newer than the last install's stamp.
  for (const char* name :
       {"vcpkg.json", "CMakePresets.json", "ports", "ports/curl",
        "ports/ffmpeg/0060-new.patch", "ports/curl/portfile.cmake", "triplets",
        "triplets/arm64-termux.cmake"}) {
    EXPECT_TRUE(inputs.contains(name)) << name;
  }
  EXPECT_FALSE(inputs.contains("vcpkg-configuration.json"));  // Not there.
}

TEST_F(VcpkgStepTest, SaysWhyItCant) {
  const Presets read = presets();
  VcpkgStep step(runner_, project_, read, false, false);
  EXPECT_EQ(step.plan("odd", no_env).error(),
            "no vcpkg triplet nowhere: neither in " +
                (project_ / "triplets").string() + " nor among vcpkg's own");
  EXPECT_EQ(step.plan("plain", no_env).error(),
            "preset plain: its CMAKE_TOOLCHAIN_FILE is not vcpkg's "
            "vcpkg.cmake");
  EXPECT_FALSE(step.plan("none", no_env));
  fs::remove(vcpkg_ / "vcpkg");
  EXPECT_TRUE(step.plan("android", no_env).error().starts_with("no vcpkg at"));
  std::ostringstream out;
  EXPECT_EQ(step.run("android", no_env, 2, out), 1);
}

TEST_F(VcpkgStepTest, AFailedInstallLeavesNoStamp) {
  const Presets read = presets();
  VcpkgStep step(runner_, project_, read, false, /*through_native=*/true);
  const auto plan = step.plan("android", no_env).value();
  EXPECT_EQ(step.command(plan, 2).front(), "native");
  EXPECT_CALL(runner_, run(_)).WillOnce(Return(1));
  std::ostringstream out;
  EXPECT_EQ(step.run("android", no_env, 2, out), 1);
  EXPECT_FALSE(fs::exists(plan.installed / VcpkgStep::kStamp));
}

// One folder for every preset of a triplet (the user, 2026-12-23: "ter um
// vcpkg dentro de cada build … ocupa um espaço absurdo").
TEST_F(VcpkgStepTest, OneFolderForEveryBuild) {
  const auto preset = [&](std::string_view name, std::string_view installed) {
    return std::format(
        R"({{"name": "{0}", "binaryDir": "${{sourceDir}}/build/build-{0}",
             "cacheVariables": {{
               "CMAKE_TOOLCHAIN_FILE": "{1}/scripts/buildsystems/vcpkg.cmake",
               "VCPKG_TARGET_TRIPLET": "arm64-android",
               {2} "VCPKG_HOST_TRIPLET": "arm64-termux",
               "VCPKG_OVERLAY_TRIPLETS": "${{sourceDir}}/triplets"}}}})",
        name, vcpkg_.string(), installed);
  };
  constexpr std::string_view kShared =
      R"("VCPKG_INSTALLED_DIR": "${sourceDir}/build/vcpkg_installed/a",)";
  write(project_ / "CMakePresets.json",
        std::format(R"({{"version": 8, "configurePresets": [{}, {}, {}]}})",
                    preset("one", kShared), preset("two", kShared),
                    preset("ci", "")));
  touch(project_ / "build/build-one/vcpkg_installed/lib/from-one");
  touch(project_ / "build/build-two/vcpkg_installed/lib/from-two");
  touch(project_ / "build/build-ci/vcpkg_installed/lib/from-ci");
  const fs::path shared = project_ / "build/vcpkg_installed/a";
  const Presets read = presets();
  VcpkgStep step(runner_, project_, read, false, false);
  const auto plan = step.plan("one", no_env).value();
  EXPECT_EQ(plan.installed, shared);
  EXPECT_TRUE(std::ranges::contains(step.command(plan, 2),
                                    "--x-install-root=" + shared.string()));
  // A failed install loses nothing: the other build's copy stays.
  EXPECT_CALL(runner_, run(_)).WillOnce(Return(1)).WillOnce(Return(0));
  std::ostringstream failed;
  EXPECT_EQ(step.run("one", no_env, 2, failed), 1);
  EXPECT_TRUE(fs::exists(shared / "lib/from-one"));  // Moved, not copied.
  EXPECT_FALSE(fs::exists(project_ / "build/build-one/vcpkg_installed"));
  EXPECT_TRUE(fs::exists(project_ / "build/build-two/vcpkg_installed"));
  // A good one: only the copies of its presets go.
  std::ostringstream out;
  EXPECT_EQ(step.run("one", no_env, 2, out), 0);
  EXPECT_FALSE(fs::exists(project_ / "build/build-two/vcpkg_installed"));
  EXPECT_TRUE(fs::exists(project_ / "build/build-ci/vcpkg_installed"));
  EXPECT_TRUE(out.str().contains("build-two/vcpkg_installed"));
  // The other preset has nothing left to install.
  std::ostringstream two;
  EXPECT_EQ(step.run("two", no_env, 2, two), 0);
  EXPECT_TRUE(two.str().contains("vcpkg: installed"));
}

TEST_F(VcpkgStepTest, NoManifestNothingToInstall) {
  fs::remove(project_ / "vcpkg.json");
  const Presets read = presets();
  std::ostringstream out;
  EXPECT_EQ(VcpkgStep(runner_, project_, read, false, false)
                .run("android", no_env, 2, out),
            0);
  EXPECT_TRUE(out.str().empty());
}

TEST(Jobs, ByTheFreeMemory) {
  using maestro::build_jobs;
  EXPECT_EQ(build_jobs(false, 0, 8), 2);
  EXPECT_EQ(build_jobs(false, 2100, 8), 3);
  EXPECT_EQ(build_jobs(false, 99999, 8), 4);
  EXPECT_EQ(build_jobs(true, 0, 16), 16);
  EXPECT_EQ(build_jobs(true, 0, 0), 4);
  const fs::path meminfo = fs::temp_directory_path() /
                           ("maestro-meminfo-" + std::to_string(getpid()));
  std::ofstream(meminfo) << "MemTotal: 8000000 kB\nMemAvailable:    2048000 "
                            "kB\n";
  EXPECT_EQ(maestro::available_mb(meminfo), 2000);
  fs::remove(meminfo);
  EXPECT_EQ(maestro::available_mb("/nowhere"), 0);
}

}  // namespace
