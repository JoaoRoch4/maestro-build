// SPDX-License-Identifier: BSD-3-Clause

// A target's build steps against a fake Runner (gmock): clean, configure,
// the build with its retry and the APK step's output, the steps `java` and
// `gradle and java` (cmakebuild.py, apkoutput.py and gradle.py's tests, in
// C++).

#include <PCH.h>

#include "apkoutput.h"
#include "cmakestep.h"
#include "gradlestep.h"
#include "presets.h"
#include "process.h"
#include "target.h"

using maestro::ApkOutput;
using maestro::BuildRequest;
using maestro::Captured;
using maestro::CMakeStep;
using maestro::GradleStep;
using maestro::Presets;
using maestro::Runner;
using maestro::Target;
using testing::_;
using testing::Invoke;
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
  MOCK_METHOD(void, sleep, (int seconds), (override));
};

// A stream that says lines, then ends with code.
auto says(std::vector<std::string> lines, int code = 0) {
  return [lines = std::move(lines), code](
             const Argv&,
             const OnLine& on_line) -> std::expected<int, std::string> {
    for (const std::string& line : lines) on_line(line);
    return code;
  };
}

// A daemon log's time, seconds_ago from now, as Gradle writes it (UTC).
std::string stamp(int seconds_ago) {
  const auto when =
      std::chrono::system_clock::now() - std::chrono::seconds(seconds_ago);
  const std::time_t seconds = std::chrono::system_clock::to_time_t(when);
  std::tm utc{};
  gmtime_r(&seconds, &utc);
  std::array<char, 32> text{};
  std::strftime(text.data(), text.size(), "%Y-%m-%dT%H:%M:%S.000+0000", &utc);
  return text.data();
}

const Target kApk{"android", "build/build-no-op", "C++, QML, Gradle"};
const Target kTermux{"termux", "build/build-termux", "C++, QML"};

class CMakeStepTest : public testing::Test {
 protected:
  CMakeStepTest()
      : root_(fs::temp_directory_path() /
              ("maestro-cmake-" + std::to_string(getpid()))) {
    fs::remove_all(root_);
    write("CMakePresets.json", R"({"version": 8, "configurePresets": [
      {"name": "android", "binaryDir": "${sourceDir}/build/build-no-op",
       "cacheVariables": {"CMAKE_TOOLCHAIN_FILE": "/new/vcpkg.cmake"}},
      {"name": "termux", "binaryDir": "${sourceDir}/build/build-termux"}]})");
    // An hour old: whatever the build dir gets now is newer.
    fs::last_write_time(
        root_ / "CMakePresets.json",
        fs::file_time_type::clock::now() - std::chrono::hours(1));
  }
  ~CMakeStepTest() override {
    std::error_code error;
    fs::remove_all(root_, error);
  }

  void write(const fs::path& relative, std::string_view text) const {
    fs::create_directories((root_ / relative).parent_path());
    std::ofstream(root_ / relative) << text;
  }
  bool exists(const fs::path& relative) const {
    return fs::exists(root_ / relative);
  }
  Presets presets() const { return Presets::read(root_).value(); }
  CMakeStep step(const Presets& read, const Target& target = kApk) {
    return {runner_,
            root_,
            read,
            target,
            /*on_pc=*/false,
            /*through_native=*/false,
            root_ / "gradle"};
  }

  fs::path root_;
  StrictMock<FakeRunner> runner_;
};

TEST_F(CMakeStepTest, ConfigureSkipsOnlyAFinishedOne) {
  const Presets read = presets();
  const Argv cmake = {"cmake", "--preset", "android"};
  std::ostringstream out;
  // Without a cache, then after a failed generate step (no build.ninja).
  EXPECT_CALL(runner_, stream(cmake, _)).Times(2).WillRepeatedly(says({}));
  EXPECT_TRUE(step(read).configure(out));
  write("build/build-no-op/CMakeCache.txt", "");
  EXPECT_TRUE(step(read).configure(out));
  write("build/build-no-op/build.ninja", "");
  EXPECT_TRUE(step(read).configure(out));
  EXPECT_TRUE(out.str().contains("is configured"));
}

TEST_F(CMakeStepTest, APresetsEditConfiguresOnce) {
  // CMake leaves CMakeCache.txt, and its date, alone when no value changed:
  // the cache stays older than the edited presets for good (2026-12-22).
  write("build/build-no-op/CMakeCache.txt", "");
  write("build/build-no-op/build.ninja", "");
  const auto edited =
      fs::file_time_type::clock::now() + std::chrono::minutes(1);
  fs::last_write_time(root_ / "CMakePresets.json", edited);
  const Presets read = presets();
  const Argv cmake = {"cmake", "--preset", "android"};
  std::ostringstream out;
  EXPECT_CALL(runner_, stream(cmake, _)).Times(2).WillRepeatedly(says({}));
  EXPECT_TRUE(step(read).configure(out));
  EXPECT_FALSE(out.str().contains("is configured"));
  EXPECT_TRUE(step(read).configure(out));
  EXPECT_TRUE(out.str().contains("is configured"));
  // Another edit: once more.
  fs::last_write_time(root_ / "CMakePresets.json",
                      edited + std::chrono::minutes(1));
  EXPECT_TRUE(step(read).configure(out));
  EXPECT_TRUE(step(read).configure(out));
}

TEST_F(CMakeStepTest, AFailedConfigureLeavesNoStamp) {
  write("build/build-no-op/CMakeCache.txt", "");
  write("build/build-no-op/build.ninja", "");
  fs::last_write_time(
      root_ / "CMakePresets.json",
      fs::file_time_type::clock::now() + std::chrono::minutes(1));
  const Presets read = presets();
  std::ostringstream out;
  EXPECT_CALL(runner_, stream(_, _))
      .Times(2)
      .WillRepeatedly(says({"CMake Error\n"}, 1));
  EXPECT_FALSE(step(read).configure(out));
  EXPECT_FALSE(step(read).configure(out));
}

TEST_F(CMakeStepTest, ZipsBuildOnlyTheirTwoTargets) {
  // The user, 2026-12-20: "Faz o maestro compilar o gallerydl e ytpdl com o
  // make": the two targets alone, in a configured build dir.
  write("build/build-no-op/CMakeCache.txt", "");
  write("build/build-no-op/build.ninja", "");
  const Presets read = presets();
  const Argv zips = {"cmake",    "--build",      "--preset",     "android",
                     "--target", "ytdlp_zipapp", "gallerydl_zip"};
  EXPECT_CALL(runner_, stream(zips, _))
      .WillOnce(says({"ytdlp_zipapp: yt-dlp 2026.12.12\n"}));
  std::ostringstream out;
  EXPECT_TRUE(step(read).zips(out));
  EXPECT_TRUE(out.str().contains("yt-dlp 2026.12.12"));
}

TEST_F(CMakeStepTest, ZipsConfigureFirstAndSayWhenTheyFail) {
  const Presets read = presets();
  testing::InSequence order;
  EXPECT_CALL(runner_, stream(Argv{"cmake", "--preset", "android"}, _))
      .WillOnce(says({}));
  EXPECT_CALL(runner_,
              stream(testing::Contains(std::string("ytdlp_zipapp")), _))
      .WillOnce(says({"make: *** [yt-dlp-extra] Error 1\n"}, 2));
  std::ostringstream out;
  EXPECT_FALSE(step(read).zips(out));
  EXPECT_TRUE(out.str().contains("the zips failed"));
}

TEST_F(CMakeStepTest, ConfigureFails) {
  const Presets read = presets();
  EXPECT_CALL(runner_, stream(_, _)).WillOnce(says({"CMake Error\n"}, 1));
  std::ostringstream out;
  EXPECT_FALSE(step(read).configure(out));
  EXPECT_TRUE(out.str().contains("cmake --preset android failed"));
}

TEST_F(CMakeStepTest, CleanKeepsTheUnityBlocks) {
  write("build/build-no-op/CMakeCache.txt",
        "CMAKE_TOOLCHAIN_FILE:FILEPATH=/new/vcpkg.cmake\n");
  write("build/build-no-op/obj/a.o", "");
  write("build/build-no-op/unitybuild/blocks.tsv", "x");
  const Presets read = presets();
  std::ostringstream out;
  // Not asked, the same toolchain: nothing goes.
  EXPECT_TRUE(step(read).clean(false, out));
  EXPECT_TRUE(exists("build/build-no-op/obj/a.o"));
  EXPECT_TRUE(step(read).clean(true, out));
  EXPECT_FALSE(exists("build/build-no-op/obj"));
  EXPECT_FALSE(exists("build/build-no-op/CMakeCache.txt"));
  EXPECT_TRUE(exists("build/build-no-op/unitybuild/blocks.tsv"));
}

TEST_F(CMakeStepTest, CleanWhenTheToolchainChanged) {
  write("build/build-no-op/CMakeCache.txt",
        "CMAKE_TOOLCHAIN_FILE:FILEPATH=/old/vcpkg.cmake\n");
  const Presets read = presets();
  EXPECT_EQ(step(read).cached("CMAKE_TOOLCHAIN_FILE"), "/old/vcpkg.cmake");
  std::ostringstream out;
  EXPECT_TRUE(step(read).clean(false, out));
  EXPECT_FALSE(exists("build/build-no-op/CMakeCache.txt"));
  EXPECT_TRUE(out.str().contains("starts over"));
}

// The compiler CMake wrote down at the configure: the NDK's clang++
// wrapper, whose path stays when termux-patch-ndk.sh points it at a new
// ~/llvm-<major>.
constexpr std::string_view kMadeBy =
    "build/build-no-op/CMakeFiles/4.5.1/CMakeCXXCompiler.cmake";
const Argv kAskTheCompiler = {"/ndk/clang++", "--version"};

std::string made_by(std::string_view version) {
  return std::format(
      "set(CMAKE_CXX_COMPILER \"/ndk/clang++\")\n"
      "set(CMAKE_CXX_COMPILER_ARG1 \"\")\n"
      "set(CMAKE_CXX_COMPILER_ID \"Clang\")\n"
      "set(CMAKE_CXX_COMPILER_VERSION \"{}\")\n",
      version);
}

Captured answers(std::string_view text, int code = 0) {
  return {code, std::string(text)};
}

TEST_F(CMakeStepTest, CleanWhenTheCompilerChanged) {
  // The OwlView's build-max on 2026-12-06: configured by clang 22.1.8, the
  // wrapper now runs ~/llvm-23, and clang 23 refused the old PCH ("uses an
  // older format that is no longer supported") while ninja saw nothing to
  // do.
  write("build/build-no-op/CMakeCache.txt",
        "CMAKE_TOOLCHAIN_FILE:FILEPATH=/new/vcpkg.cmake\n");
  write(kMadeBy, made_by("22.1.8"));
  write("build/build-no-op/MediaPlayer/cmake_pch.hxx.pch", "");
  write("build/build-no-op/unitybuild/blocks.tsv", "x");
  EXPECT_CALL(runner_, capture(kAskTheCompiler))
      .WillOnce(Return(answers(
          "clang version 23.1.7 (https://github.com/llvm/llvm-project)\n"
          "Target: aarch64-unknown-linux-android36\n")));
  const Presets read = presets();
  std::ostringstream out;
  EXPECT_TRUE(step(read).clean(false, out));
  EXPECT_FALSE(exists("build/build-no-op/MediaPlayer"));
  EXPECT_FALSE(exists("build/build-no-op/CMakeCache.txt"));
  EXPECT_TRUE(exists("build/build-no-op/unitybuild/blocks.tsv"));
  EXPECT_TRUE(out.str().contains("clang 22.1.8"));
  EXPECT_TRUE(out.str().contains("clang 23.1.7"));
  EXPECT_TRUE(out.str().contains("starts over"));
}

TEST_F(CMakeStepTest, NoCleanForTheSameCompiler) {
  write("build/build-no-op/CMakeCache.txt",
        "CMAKE_TOOLCHAIN_FILE:FILEPATH=/new/vcpkg.cmake\n");
  write(kMadeBy, made_by("21.0.0"));
  write("build/build-no-op/obj/a.o", "");
  // The NDK's own clang says more before its version.
  EXPECT_CALL(runner_, capture(kAskTheCompiler))
      .WillOnce(Return(answers(
          "Android (13624864, +pgo, +bolt, +lto, +mlgo, based on r563880c) "
          "clang version 21.0.0 (https://android.googlesource.com/x)\n")));
  const Presets read = presets();
  std::ostringstream out;
  EXPECT_TRUE(step(read).clean(false, out));
  EXPECT_TRUE(exists("build/build-no-op/obj/a.o"));
  EXPECT_FALSE(out.str().contains("starts over"));
}

TEST_F(CMakeStepTest, NoCleanWhenTheCompilerDoesNotAnswer) {
  write("build/build-no-op/CMakeCache.txt",
        "CMAKE_TOOLCHAIN_FILE:FILEPATH=/new/vcpkg.cmake\n");
  write(kMadeBy, made_by("22.1.8"));
  write("build/build-no-op/obj/a.o", "");
  // Gone, then a compiler that isn't clang: the dir stays either way.
  EXPECT_CALL(runner_, capture(kAskTheCompiler))
      .WillOnce(Return(std::unexpected(std::string("no such file"))))
      .WillOnce(Return(answers("g++ (GCC) 16.0.1\n")));
  const Presets read = presets();
  std::ostringstream out;
  EXPECT_TRUE(step(read).clean(false, out));
  EXPECT_TRUE(step(read).clean(false, out));
  EXPECT_TRUE(exists("build/build-no-op/obj/a.o"));
  EXPECT_FALSE(out.str().contains("starts over"));
}

TEST_F(CMakeStepTest, BuildAgainAfterThePointerTagAbort) {
  const Presets read = presets();
  const Argv build = {"cmake", "--build", "--preset", "termux", "-j", "3"};
  EXPECT_CALL(runner_, stream(build, _))
      .WillOnce(says({"ld.lld: Pointer tag for 0x1 was truncated\n"}, 1))
      .WillOnce(says({"[2/2] Linking MediaPlayerApp\n"}));
  std::ostringstream out;
  EXPECT_TRUE(step(read, kTermux).build(3, false, out));
  EXPECT_TRUE(out.str().contains("building again"));
  EXPECT_TRUE(out.str().contains("==> build (C++, QML): "));
}

TEST_F(CMakeStepTest, AFailedApkStepShowsItsLog) {
  const Presets read = presets();
  EXPECT_CALL(runner_, stream(_, _))
      .WillOnce(says({"[3/3] Creating APK for MediaPlayerApp\n",
                      "Resolved dependency x\n", "FAILURE: Build failed\n"},
                     1));
  std::ostringstream out;
  EXPECT_FALSE(step(read).build(2, false, out));
  // The file's end, which the screen showed only in part.
  EXPECT_TRUE(out.str().contains("its last 60 lines"));
  EXPECT_TRUE(out.str().contains("  Resolved dependency x"));
  EXPECT_TRUE(out.str().contains("the build failed"));
}

TEST_F(CMakeStepTest, TheWholeTargetInOrder) {
  write("build/build-termux/CMakeCache.txt", "");
  write("build/build-termux/build.ninja", "");
  const Presets read = presets();
  // No vcpkg.json: no vcpkg; configured: no CMake; termux: no Gradle.
  EXPECT_CALL(
      runner_,
      stream(Argv{"cmake", "--build", "--preset", "termux", "-j", "5"}, _))
      .WillOnce(says({}));
  // What it will make and why, then how much ccache had.
  EXPECT_CALL(runner_, capture(Argv{"ccache", "--print-stats"}))
      .WillOnce(Return(answers("cache_miss\t1\n")))
      .WillOnce(Return(answers("cache_miss\t3\n")));
  EXPECT_CALL(runner_, capture(testing::Contains("sh")))
      .WillOnce(Return(answers("ninja explain: output a.o older than most "
                               "recent input ../../src/a.h (1 vs 2)\n")));
  std::ostringstream out;
  EXPECT_EQ(
      step(read, kTermux)
          .run(BuildRequest{.clean = false, .jobs = 5, .verbose = false}, out),
      0);
  EXPECT_TRUE(out.str().contains("1 step(s): ../../src/a.h changed"));
  EXPECT_TRUE(out.str().contains("0 of 2 compiles were kept"));
}

// The libraries went from <build dir>/vcpkg_installed to one folder for every
// build: the cache, which names the old one, goes once. A cache with the new
// folder stays, however its path is written.
TEST_F(CMakeStepTest, ConfiguresAgainOnceWhenTheLibrariesMoved) {
  write("CMakePresets.json", R"({"version": 8, "configurePresets": [
    {"name": "termux", "binaryDir": "${sourceDir}/build/build-termux",
     "cacheVariables": {
       "VCPKG_INSTALLED_DIR": "${sourceDir}/build/vcpkg_installed/t"}}]})");
  const Presets read = presets();
  const Argv cmake = {"cmake", "--preset", "termux"};
  const BuildRequest request{.clean = false, .jobs = 5, .verbose = false};
  EXPECT_CALL(runner_, capture(_)).WillRepeatedly(Return(answers("", 1)));
  EXPECT_CALL(
      runner_,
      stream(Argv{"cmake", "--build", "--preset", "termux", "-j", "5"}, _))
      .WillRepeatedly(says({}));
  write("build/build-termux/build.ninja", "");
  write("build/build-termux/unitybuild/blocks.tsv", "x");
  write("build/build-termux/CMakeFiles/a.o", "");
  write("build/build-termux/CMakeCache.txt",
        "VCPKG_INSTALLED_DIR:PATH=/a/build/build-termux/vcpkg_installed\n");
  EXPECT_CALL(runner_, stream(cmake, _)).WillOnce(says({}));
  std::ostringstream out;
  EXPECT_EQ(step(read, kTermux).run(request, out), 0);
  EXPECT_TRUE(out.str().contains("configured again, once"));
  EXPECT_FALSE(exists("build/build-termux/CMakeFiles/a.o"));
  EXPECT_TRUE(exists("build/build-termux/unitybuild/blocks.tsv"));
  // As the new configure leaves it, its path through another link.
  write("build/build-termux/CMakeCache.txt",
        "VCPKG_INSTALLED_DIR:PATH=/link/build/vcpkg_installed/t\n");
  write("build/build-termux/CMakeFiles/a.o", "");
  std::ostringstream again;
  EXPECT_EQ(step(read, kTermux).run(request, again), 0);
  EXPECT_FALSE(again.str().contains("configured again, once"));
  EXPECT_TRUE(exists("build/build-termux/CMakeFiles/a.o"));
}

TEST(ApkOutputAndGradle, TheApkStepsLogsAndTheSummary) {
  const fs::path folder = fs::temp_directory_path() /
                          ("maestro-gradle-" + std::to_string(getpid()));
  fs::remove_all(folder);
  const fs::path daemon = folder / "gradle/daemon/9.8.1";
  fs::create_directories(daemon);
  std::ofstream(daemon / "daemon-2.out.log")
      << stamp(3600) << " [INFO] [org.gradle.Old] an older build\n"
      << stamp(2) << " [DEBUG] [org.gradle.X] a debug line\n"
      << stamp(1) << " [ERROR] [org.gradle.Y] it broke\n"
      << "\tat org.gradle.Y.run(Y.java:1)\n";
  const std::vector<std::string> build = {
      "[2/3] Copying MediaPlayerApp binary to apk folder\n",
      "[3/3] Creating APK for MediaPlayerApp\n",
      "Generating Android Package\n",
      "Starting a Gradle Daemon, 2 incompatible and 1 stopped Daemons could "
      "not be reused\n",
      "Resolved dependency androidx.core:core:1.19.1\n",
      "> Task :preBuild UP-TO-DATE\n",
      "> Task :packageRelease\n",
      "> Task :desugar FROM-CACHE\n",
      "Foo.java:19: warning: [serial] no serialVersionUID\n",
      "BUILD SUCCESSFUL in 19s\n"};
  const auto since =
      std::chrono::system_clock::now() - std::chrono::seconds(30);
  ApkOutput output(folder / "logs", "android", since, /*verbose=*/false);
  std::vector<std::string> screen;
  for (const std::string& line : build) {
    if (output.show(line)) screen.push_back(line);
  }
  EXPECT_TRUE(output.close());
  // The screen: the steps, the tasks, warnings, the result; not the info
  // lines, which the file keeps.
  EXPECT_EQ(std::ranges::count(
                screen, "Resolved dependency androidx.core:core:1.19.1\n"),
            0);
  EXPECT_EQ(std::ranges::count(screen, "> Task :packageRelease\n"), 1);
  EXPECT_EQ(std::ranges::count(
                screen, "Foo.java:19: warning: [serial] no serialVersionUID\n"),
            1);
  EXPECT_EQ(std::ranges::count(
                screen, "[2/3] Copying MediaPlayerApp binary to apk folder\n"),
            1);
  StrictMock<FakeRunner> runner;
  const GradleStep gradle(runner, folder, "build/build-no-op",
                          folder / "gradle");
  std::ostringstream out;
  gradle.summary(out, build, since, &output);
  const std::string said = out.str();
  std::ifstream gradle_log(output.path());
  const std::string file{std::istreambuf_iterator<char>(gradle_log), {}};
  std::ifstream java_log(output.java_path());
  const std::string java{std::istreambuf_iterator<char>(java_log), {}};
  fs::remove_all(folder);
  EXPECT_TRUE(file.contains("Resolved dependency"));
  EXPECT_FALSE(file.contains("Copying MediaPlayerApp"));
  EXPECT_TRUE(said.contains("==> gradle and java"));
  EXPECT_TRUE(said.contains("2 incompatible and 1 stopped"));
  EXPECT_TRUE(said.contains("BUILD SUCCESSFUL in 19s"));
  EXPECT_TRUE(said.contains("tasks: 1 executed, 1 from-cache, 1 up-to-date"));
  EXPECT_TRUE(said.contains("ran: :packageRelease"));
  EXPECT_TRUE(said.contains("it broke"));
  EXPECT_FALSE(said.contains("a debug line"));
  EXPECT_FALSE(said.contains("an older build"));
  EXPECT_TRUE(said.contains("gradle's log (info level):"));
  EXPECT_TRUE(said.contains("java's log (the daemon, every level):"));
  // The java log keeps every level and the stack trace's lines.
  EXPECT_TRUE(java.contains("a debug line"));
  EXPECT_TRUE(java.contains("\tat org.gradle.Y.run(Y.java:1)"));
}

TEST(ApkOutputAndGradle, SaysSoWhenGradleDidntRun) {
  StrictMock<FakeRunner> runner;
  const GradleStep gradle(runner, "/nowhere", "build", "/nowhere/.gradle");
  std::ostringstream out;
  gradle.summary(out, {"[1/2] clang-format on the sources\n"}, {}, nullptr);
  EXPECT_TRUE(out.str().contains("Gradle didn't run: the APK was up to date"));
}

TEST(ApkOutputAndGradle, PropertiesAndDaemonTimes) {
  const fs::path file =
      fs::temp_directory_path() / ("maestro-props-" + std::to_string(getpid()));
  std::ofstream(file) << "# a comment\n! another\n\norg.gradle.jvmargs="
                         "-Xmx1536m -Dx=y\n  android.useAndroidX = true\n";
  EXPECT_EQ(GradleStep::properties(file),
            (std::map<std::string, std::string>{
                {"org.gradle.jvmargs", "-Xmx1536m -Dx=y"},
                {"android.useAndroidX", "true"}}));
  fs::remove(file);
  EXPECT_TRUE(GradleStep::properties("/nowhere").empty());
  const auto utc = GradleStep::daemon_time("2026-12-05T12:00:00.000+0000");
  const auto west = GradleStep::daemon_time("2026-12-05T08:00:00.000-0400");
  ASSERT_TRUE(utc && west);
  EXPECT_EQ(*utc, *west);
  EXPECT_FALSE(GradleStep::daemon_time("not a time"));
}

TEST(ApkOutputAndGradle, TheJavaReport) {
  const fs::path root =
      fs::temp_directory_path() / ("maestro-java-" + std::to_string(getpid()));
  fs::remove_all(root);
  fs::create_directories(root / "android/gradle/wrapper");
  std::ofstream(root / "android/gradle/wrapper/gradle-wrapper.properties")
      << "distributionUrl=https\\://services.gradle.org/distributions/"
         "gradle-9.8.1-bin.zip\n";
  std::ofstream(root / GradleStep::kGradleFile)
      << "repositories {\n    google()\n    mavenCentral()\n}\n"
         "dependencies {\n    \"implementation\"(\"androidx.core:core:1.19.1\")"
         "\n    classpath 'com.android.tools.build:gradle:9.4.1'\n}\n";
  fs::create_directories(root / ".gradle");
  std::ofstream(root / ".gradle/gradle.properties")
      << "org.gradle.jvmargs=-Xmx1536m\n";
  StrictMock<FakeRunner> runner;
  EXPECT_CALL(runner, capture(_))
      .WillOnce(Return(Captured{.code = 0, .out = "openjdk 25\n"}));
  std::ostringstream out;
  GradleStep(runner, root, "build/build-no-op", root / ".gradle")
      .report(out, false);
  fs::remove_all(root);
  const std::string said = out.str();
  EXPECT_TRUE(said.contains("gradle: gradle-9.8.1-bin.zip"));
  EXPECT_TRUE(said.contains("maven repositories: google(), mavenCentral()"));
  EXPECT_TRUE(said.contains("  implementation androidx.core:core:1.19.1"));
  EXPECT_TRUE(
      said.contains("  classpath      com.android.tools.build:gradle:"
                    "9.4.1"));
  EXPECT_TRUE(said.contains("org.gradle.jvmargs=-Xmx1536m  (~/.gradle)"));
  EXPECT_TRUE(said.contains("  openjdk 25"));
}

}  // namespace
