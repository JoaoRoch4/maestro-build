// SPDX-License-Identifier: BSD-3-Clause

// BuildCleanup: what it removes at a run's end and what it never touches
// (buildapk/tests/test_cleanup.py), and the presets' vcpkg (Presets). Every
// path is a temporary folder: a stand-in vcpkg, ~/.gradle and /proc.

#include <PCH.h>

#include "buildcleanup.h"
#include "presets.h"

namespace fs = std::filesystem;
using maestro::BuildCleanup;
using maestro::Presets;

namespace {

class Scratch {
 public:
  Scratch()
      : root_(fs::temp_directory_path() /
              std::format("maestro-test-cleanup-{}", ::getpid())) {
    fs::remove_all(root_);
    fs::create_directories(root_ / "proc");
  }
  ~Scratch() {
    std::error_code error;
    fs::remove_all(root_, error);
  }
  Scratch(const Scratch&) = delete;
  Scratch& operator=(const Scratch&) = delete;

  fs::path vcpkg() const { return root_ / "vcpkg"; }
  fs::path gradle() const { return root_ / "gradle"; }
  fs::path proc() const { return root_ / "proc"; }
  const fs::path& root() const { return root_; }

  // A file of size bytes, its folders made.
  static fs::path write(const fs::path& path, std::size_t size = 10) {
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << std::string(size, 'x');
    return path;
  }
  // A process in the stand-in /proc: its folder and its command line.
  void running(int pid, std::initializer_list<std::string_view> argv) const {
    const fs::path folder = proc() / std::to_string(pid);
    fs::create_directories(folder);
    std::ofstream file(folder / "cmdline", std::ios::binary);
    for (const std::string_view arg : argv) file << arg << '\0';
  }
  BuildCleanup cleanup() const { return {{vcpkg()}, gradle(), proc()}; }

 private:
  fs::path root_;
};

bool empty_folder(const fs::path& folder) {
  return fs::is_directory(folder) && fs::is_empty(folder);
}

}  // namespace

TEST_CASE("cleanup: vcpkg's leftovers go and its caches stay", "[cleanup]") {
  Scratch scratch;
  const fs::path vcpkg = scratch.vcpkg();
  Scratch::write(vcpkg / "packages/zlib_arm64-android36/lib/libz.a", 100);
  Scratch::write(vcpkg / "buildtrees/zlib/src/zlib.c", 50);
  Scratch::write(vcpkg / "buildtrees/detect_compiler/config.log", 5);
  const std::vector<fs::path> kept = {
      Scratch::write(vcpkg / "downloads/zlib-1.3.2.tar.gz"),
      Scratch::write(vcpkg / "vcpkg"),
      Scratch::write(vcpkg / "scripts/buildsystems/vcpkg.cmake")};
  std::ostringstream out;
  CHECK(scratch.cleanup().run(out) == 155);
  // The folders stay, empty: vcpkg makes them again anyway.
  CHECK(empty_folder(vcpkg / "packages"));
  CHECK(empty_folder(vcpkg / "buildtrees"));
  for (const fs::path& path : kept) CHECK(fs::exists(path));
  CHECK(out.str().contains("vcpkg: packages/ emptied, 1 folder(s)"));
  CHECK(out.str().contains("vcpkg: buildtrees/ emptied, 2 folder(s)"));
}

TEST_CASE("cleanup: a link in the leftovers goes, not what it names",
          "[cleanup]") {
  Scratch scratch;
  const fs::path kept = Scratch::write(scratch.root() / "elsewhere/keep.txt");
  const fs::path link = scratch.vcpkg() / "buildtrees/port";
  fs::create_directories(link.parent_path());
  fs::create_directory_symlink(kept.parent_path(), link);
  std::ostringstream out;
  scratch.cleanup().run(out);
  CHECK_FALSE(fs::is_symlink(link));
  CHECK(fs::exists(kept));
}

TEST_CASE("cleanup: vcpkg untouched while a vcpkg runs", "[cleanup]") {
  Scratch scratch;
  const fs::path package = Scratch::write(
      scratch.vcpkg() / "packages/fmt_arm64-termux/lib/libfmt.a");
  scratch.running(4242, {"/data/home/vcpkg/vcpkg", "install"});
  std::ostringstream out;
  CHECK(scratch.cleanup().run(out) == 0);
  CHECK(fs::exists(package));
  CHECK(out.str().contains("a vcpkg is running"));
}

TEST_CASE("cleanup: another process doesn't hold vcpkg back", "[cleanup]") {
  Scratch scratch;
  Scratch::write(scratch.vcpkg() / "packages/fmt_arm64-termux/lib/libfmt.a");
  scratch.running(4243, {"cmake", "--preset", "android"});
  std::ostringstream out;
  CHECK(scratch.cleanup().run(out) > 0);
}

TEST_CASE("cleanup: only the logs of Gradle's stopped daemons", "[cleanup]") {
  Scratch scratch;
  const fs::path daemon = scratch.gradle() / "daemon/9.8.1";
  const fs::path stopped = Scratch::write(daemon / "daemon-100.out.log", 30);
  const fs::path alive = Scratch::write(daemon / "daemon-200.out.log", 30);
  const fs::path registry = Scratch::write(daemon / "registry.bin");
  scratch.running(200, {"java", "GradleDaemon"});
  std::ostringstream out;
  CHECK(scratch.cleanup().run(out) == 30);
  CHECK_FALSE(fs::exists(stopped));
  CHECK(fs::exists(alive));
  CHECK(fs::exists(registry));
  CHECK(out.str().contains("gradle: 1 log(s) of stopped daemons"));
}

TEST_CASE("cleanup: nothing there is nothing to do", "[cleanup]") {
  Scratch scratch;
  std::ostringstream out;
  CHECK(scratch.cleanup().run(out) == 0);
  CHECK(out.str() == "nothing to remove\n");
}

TEST_CASE("the presets' vcpkg, through what they inherit", "[presets]") {
  // The shape of OwlView's CMakePresets.json: a string or an object for a
  // variable, inherits as a string or a list, $env{} and ${sourceDir}.
  constexpr std::string_view kJson = R"({
    "version": 8,
    "configurePresets": [
      {"name": "android", "binaryDir": "${sourceDir}/build/build-no-op",
       "condition": {"type": "equals", "lhs": "a", "rhs": "a"},
       "cacheVariables": {
         "CMAKE_TOOLCHAIN_FILE":
           "/data/data/com.termux/files/home/vcpkg/scripts/buildsystems/vcpkg.cmake",
         "MEDIAPLAYER_UNITY": true,
         "X": {"type": "PATH", "value": "${sourceDir}/x"}}},
      {"name": "android-max", "inherits": "android",
       "cacheVariables": {"MEDIAPLAYER_UNITY": false}},
      {"name": "pc-base", "hidden": true,
       "cacheVariables": {
         "CMAKE_TOOLCHAIN_FILE":
           "$env{VCPKG_ROOT}/scripts/buildsystems/vcpkg.cmake"}},
      {"name": "pc-android", "inherits": ["pc-base"]},
      {"name": "plain"}
    ]
  })";
  auto presets = Presets::parse(kJson, "/p");
  REQUIRE(presets);
  const Presets::Env env =
      [](const std::string& name) -> std::optional<std::string> {
    if (name == "VCPKG_ROOT") return "/opt/vcpkg";
    return std::nullopt;
  };
  CHECK(presets->vcpkg_root("android", env).value() ==
        fs::path("/data/data/com.termux/files/home/vcpkg"));
  CHECK(presets->vcpkg_root("android-max", env).value() ==
        presets->vcpkg_root("android", env).value());
  CHECK(presets->vcpkg_root("pc-android", env).value() ==
        fs::path("/opt/vcpkg"));
  CHECK(presets->vcpkg_root("plain", env).value() == std::nullopt);
  CHECK_FALSE(presets->vcpkg_root("nope", env));
  const auto variables = presets->cache_variables("android-max", env);
  REQUIRE(variables);
  CHECK(variables->at("MEDIAPLAYER_UNITY") == "OFF");
  CHECK(variables->at("X") == "/p/x");
}
