// SPDX-License-Identifier: BSD-3-Clause

// Every build dir in build/, and ready-apk/ (2026-12-03): what
// buildapk/tests/test_layout.py checks, against the C++ BuildLayout and
// ReadyApk.

#include <PCH.h>

#include "buildlayout.h"
#include "packages.h"
#include "readyapk.h"
#include "target.h"

namespace fs = std::filesystem;
using maestro::BuildLayout;
using maestro::Packages;
using maestro::ReadyApk;
using maestro::Target;

namespace {

// A project of the tests', removed with it.
class Folder {
 public:
  explicit Folder(std::string_view name)
      : root_(fs::temp_directory_path() /
              std::format("maestro-test-{}-{}", name, ::getpid())) {
    fs::remove_all(root_);
    fs::create_directories(root_);
  }
  ~Folder() {
    std::error_code error;
    fs::remove_all(root_, error);
  }
  Folder(const Folder&) = delete;
  Folder& operator=(const Folder&) = delete;

  const fs::path& root() const { return root_; }

  // Each file with "x" in it, its folders made.
  void make(std::initializer_list<std::string_view> names) const {
    for (const std::string_view name : names) write(name, "x");
  }
  void write(std::string_view name, std::string_view text) const {
    const fs::path path = root_ / name;
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
  }
  std::string read(std::string_view name) const {
    std::ifstream in(root_ / name, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
  }
  bool exists(std::string_view name) const { return fs::exists(root_ / name); }

 private:
  fs::path root_;
};

const Packages kPackages{"com.rocha.owlview", "com.rocha.owlview"};

}  // namespace

TEST_CASE("an old build dir's name, as the new layout has it", "[layout]") {
  CHECK(BuildLayout::repoint_text("build") == "build/build-no-op");
  CHECK(BuildLayout::repoint_text("build-max/compile_commands.json") ==
        "build/build-max/compile_commands.json");
  CHECK(BuildLayout::repoint_text(
            "buildDir=\"build:build/Config:build-max/MediaControls\"\n") ==
        "buildDir=\"build/build-no-op:build/build-no-op/Config:"
        "build/build-max/MediaControls\"\n");
  // Part of another name or path: left as it is.
  CHECK(BuildLayout::repoint_text("builds/x") == "builds/x");
  CHECK(BuildLayout::repoint_text("src/build/x") == "src/build/x");
  CHECK(BuildLayout::repoint_text("my-build x") == "my-build x");
  CHECK(BuildLayout::repoint_text("build.ninja") == "build.ninja");
  CHECK(BuildLayout::repoint_text("build-") == "build-");
}

TEST_CASE("the old layout moves into build/ once", "[layout]") {
  Folder project("layout-old");
  project.make({"build/CMakeCache.txt", "build/build.ninja",
                "build/CMakeFiles/x.cmake", "build/unitybuild/blocks.tsv",
                "build-max/CMakeCache.txt", "build-max/thinlto-cache/a",
                "build-termux/MediaPlayerApp", "src/a.cpp"});
  project.write(".qmlls.ini",
                "[General]\nbuildDir=\"build:build/Config:build/"
                "MediaControls\"\n");
  fs::create_symlink("build-max/compile_commands.json",
                     project.root() / "compile_commands.json");
  std::ostringstream out;
  const std::vector<std::string> moved =
      BuildLayout(project.root()).migrate(out);
  CHECK(moved ==
        std::vector<std::string>{"build/ -> build/build-no-op/",
                                 "build-max/ -> build/build-max/",
                                 "build-termux/ -> build/build-termux/"});
  std::vector<std::string> inside;
  for (const auto& entry : fs::directory_iterator(project.root() / "build")) {
    inside.push_back(entry.path().filename().string());
  }
  std::ranges::sort(inside);
  CHECK(inside ==
        std::vector<std::string>{"build-max", "build-no-op", "build-termux"});
  // The unity blocks and the caches stay; CMake's own go.
  CHECK(project.exists("build/build-no-op/unitybuild/blocks.tsv"));
  CHECK(project.exists("build/build-no-op/build.ninja"));
  CHECK_FALSE(project.exists("build/build-no-op/CMakeCache.txt"));
  CHECK_FALSE(project.exists("build/build-no-op/CMakeFiles"));
  CHECK(project.exists("build/build-max/thinlto-cache/a"));
  CHECK_FALSE(project.exists("build/build-max/CMakeCache.txt"));
  CHECK(project.exists("build/build-termux/MediaPlayerApp"));
  CHECK_FALSE(project.exists("build-max"));
  CHECK(project.exists("src/a.cpp"));
  CHECK(project.read(".qmlls.ini") ==
        "[General]\nbuildDir=\"build/build-no-op:"
        "build/build-no-op/Config:build/build-no-op/MediaControls\"\n");
  CHECK(fs::read_symlink(project.root() / "compile_commands.json") ==
        "build/build-max/compile_commands.json");
  // Once only.
  CHECK(BuildLayout(project.root()).migrate(out).empty());
  CHECK(out.str().empty());
}

TEST_CASE("the new layout is left as it is", "[layout]") {
  Folder project("layout-new");
  project.make(
      {"build/build-no-op/CMakeCache.txt", "build/build-max/CMakeCache.txt"});
  std::ostringstream out;
  CHECK(BuildLayout(project.root()).migrate(out).empty());
  CHECK(project.exists("build/build-no-op/CMakeCache.txt"));
}

TEST_CASE("a build dir already moved keeps the old one beside it", "[layout]") {
  Folder project("layout-both");
  project.make({"build/build-max/CMakeCache.txt", "build-max/CMakeCache.txt"});
  std::ostringstream out;
  CHECK(BuildLayout(project.root()).migrate(out).empty());
  CHECK(out.str().contains("build-max/ stays"));
  CHECK(project.exists("build-max/CMakeCache.txt"));
  CHECK(project.exists("build/build-max/CMakeCache.txt"));
}

TEST_CASE("a signed APK copied to ready-apk/<package>-<version>.apk",
          "[readyapk]") {
  Folder project("readyapk");
  project.write("VERSION", "0.0.12\n");
  const Target app{"android", "build/build-no-op", "C++, QML, Gradle"};
  const Target debug{"android-debug", "build/build-debug",
                     "C++ (Debug), QML, Gradle", true};
  const Target cloud{"android-ci-max", "build/build-cloud",
                     "GitHub Actions", false,
                     ".debug",         "release"};
  for (const Target& target : {app, debug, cloud}) {
    project.write(target.signed_apk(), target.preset);
  }
  // A cloud build's version is its commit's, written beside the APK.
  project.write("build/build-cloud/VERSION", "0.0.10");
  for (const Target& target : {app, debug, cloud}) {
    REQUIRE(ReadyApk(target, project.root(), kPackages).keep());
  }
  std::vector<std::string> ready;
  for (const auto& entry :
       fs::directory_iterator(project.root() / ReadyApk::kReady)) {
    ready.push_back(entry.path().filename().string());
  }
  std::ranges::sort(ready);
  CHECK(ready ==
        std::vector<std::string>{"com.rocha.owlview-0.0.10.apk",
                                 "com.rocha.owlview-0.0.12.apk",
                                 "com.rocha.owlview.debug-0.0.12.apk"});
  CHECK(project.read("ready-apk/com.rocha.owlview-0.0.10.apk") ==
        "android-ci-max");
  // The same version again replaces its file.
  project.write(app.signed_apk(), "again");
  REQUIRE(ReadyApk(app, project.root(), kPackages).keep());
  CHECK(project.read("ready-apk/com.rocha.owlview-0.0.12.apk") == "again");
}

TEST_CASE("ready-apk: the reldebug name, an unknown version, no APK",
          "[readyapk]") {
  Folder project("readyapk-names");
  const Target reldebug{"android-relwithdebinfo", "build/build-relwithdebinfo",
                        "C++ (RelWithDebInfo), QML, Gradle", true, ".reldebug"};
  const ReadyApk ready(reldebug, project.root(), kPackages);
  CHECK(ready.version() == "unknown");
  project.write("VERSION", "  1.2.3  \n");
  CHECK(ready.path() ==
        project.root() / "ready-apk/com.rocha.owlview.reldebug-1.2.3.apk");
  // Not signed: why, not a copy.
  CHECK_FALSE(ready.keep());
}
