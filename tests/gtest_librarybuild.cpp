// SPDX-License-Identifier: BSD-3-Clause

// owl-stl and vkl compiled by their build.py (librarybuild.h; the user,
// 2026-12-22: "Faz maestro compilar o owlstl e vkl na aba projetos e
// automaticamente se tiver defasado"): outdated by the dates of the sources,
// a failure not tried again until one changes, one after another. No program
// runs and nothing is signaled: the runner and the hooks answer.

#include <PCH.h>
#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "librarybuild.h"
#include "phone.h"
#include "project.h"

namespace {

namespace fs = std::filesystem;

using maestro::Captured;
using maestro::LibraryBuild;
using maestro::LibraryRuns;
using maestro::LibraryState;
using maestro::PhoneAccess;
using testing::ElementsAre;
using testing::HasSubstr;
using testing::IsEmpty;

using Argv = std::vector<std::string>;

const PhoneAccess kPc{.on_pc = true, .through_native = false};

// What the hooks see: plain function pointers, so they read these.
struct LibraryWorld {
  std::string cmdline;
  std::vector<pid_t> stopped;
};
LibraryWorld g_libraries;

LibraryBuild::Hooks hooks() {
  return {.cmdline_of = [](pid_t) { return g_libraries.cmdline; },
          .stop =
              [](pid_t pid) {
                g_libraries.stopped.push_back(pid);
                return true;
              }};
}

class LibraryRunner : public maestro::Runner {
 public:
  std::vector<Argv> argvs;
  std::vector<std::string> folders;
  std::vector<Argv> started;
  int code = 0;

  std::expected<int, std::string> run(const Argv&) override { return 0; }
  std::expected<Captured, std::string> capture(const Argv&) override {
    return Captured{0, ""};
  }
  std::expected<int, std::string> stream(
      const Argv& argv,
      const std::function<void(std::string_view)>& on_line) override {
    argvs.push_back(argv);
    folders.push_back(fs::current_path().filename().string());
    on_line("libowl.a\n");
    return code;
  }
  std::expected<pid_t, std::string> start(const Argv& argv) override {
    started.push_back(argv);
    return 4242;
  }
  void sleep(int) override {}
};

class LibraryBuildTest : public testing::Test {
 protected:
  void SetUp() override {
    g_libraries = {};
    before_ = fs::current_path();
    root_ = fs::temp_directory_path() /
            std::format("maestro-librarybuild-{}", ::getpid());
    fs::remove_all(root_);
    fs::create_directories(root_);
    root_ = fs::canonical(root_);
    stl_ = library("owl-stl", "LIBS = \"libs\"\n");
    vkl_ = library("Upper-Level-Vulkan", "\"--no-tests\" \"libs\"\n");
  }
  void TearDown() override {
    fs::current_path(before_);
    std::error_code error;
    fs::remove_all(root_, error);
  }
  fs::path library(const std::string& name, std::string_view script) {
    const fs::path folder = root_ / name;
    fs::create_directories(folder / ".git");
    fs::create_directories(folder / "src");
    std::ofstream(folder / "CMakeLists.txt") << "\n";
    std::ofstream(folder / "build.py") << script;
    std::ofstream(folder / "src" / "a.cpp") << "\n";
    return folder;
  }
  // file written, a while after every other one.
  static void edit(const fs::path& file) {
    fs::create_directories(file.parent_path());
    std::ofstream(file) << "edited\n";
    fs::last_write_time(
        file, fs::file_time_type::clock::now() + std::chrono::hours(++hours_));
  }
  LibraryState state(const fs::path& project) const {
    return LibraryBuild::state(project, hooks());
  }
  int run(const std::vector<fs::path>& projects, PhoneAccess access = kPc) {
    return LibraryBuild(runner_, access, out_, hooks()).run(projects);
  }

  static inline int hours_ = 0;
  fs::path before_;
  fs::path root_;
  fs::path stl_;
  fs::path vkl_;
  LibraryRunner runner_;
  std::ostringstream out_;
};

TEST_F(LibraryBuildTest, OutdatedUntilBuiltAndAgainAfterAnEdit) {
  EXPECT_EQ(maestro::project_kind(stl_), maestro::ProjectKind::kLibrary);
  EXPECT_EQ(state(stl_), LibraryState::kOutdated);
  EXPECT_EQ(run({stl_}), 0);
  EXPECT_EQ(state(stl_), LibraryState::kBuilt);
  // What a build leaves and the documentation aren't sources.
  for (const char* file :
       {"build/linux-release/x.cpp", "libs/linux-release/libowl.a",
        "deps/volk/volk.c", "__pycache__/build.pyc", ".git/index", "README.md",
        "compile_commands.json"}) {
    edit(stl_ / file);
    EXPECT_EQ(state(stl_), LibraryState::kBuilt) << file;
  }
  edit(stl_ / "src" / "a.cpp");
  EXPECT_EQ(state(stl_), LibraryState::kOutdated);
}

TEST_F(LibraryBuildTest, EachByItsScriptOneAfterAnother) {
  EXPECT_EQ(run({stl_, vkl_}), 0);
  EXPECT_THAT(runner_.folders, ElementsAre("owl-stl", "Upper-Level-Vulkan"));
  ASSERT_EQ(runner_.argvs.size(), 2U);
  EXPECT_THAT(runner_.argvs[0],
              ElementsAre("python3", "build.py", "--type", "release"));
  // vkl's tests are left out, by the switch its script has.
  EXPECT_THAT(runner_.argvs[1], ElementsAre("python3", "build.py", "--type",
                                            "release", "--no-tests"));
  std::ifstream log(LibraryBuild::log_path(stl_));
  const std::string text(std::istreambuf_iterator<char>(log), {});
  EXPECT_THAT(text, HasSubstr("libowl.a\n"));
  EXPECT_TRUE(text.ends_with("== exit 0\n"));
}

TEST_F(LibraryBuildTest, OnThePhoneInTermux) {
  EXPECT_EQ(run({stl_}, {.on_pc = false, .through_native = true}), 0);
  ASSERT_EQ(runner_.argvs.size(), 1U);
  EXPECT_EQ(runner_.argvs[0].front(), "native");
}

TEST_F(LibraryBuildTest, AFailureWaitsForAnEditAndStopsNoOther) {
  runner_.code = 3;
  EXPECT_EQ(run({stl_, vkl_}), 3);
  EXPECT_EQ(runner_.argvs.size(), 2U);
  EXPECT_EQ(state(stl_), LibraryState::kFailed);
  const auto none = LibraryBuild::choose(root_, {}, hooks());
  ASSERT_TRUE(none.has_value());
  EXPECT_THAT(*none, IsEmpty());
  edit(stl_ / "src" / "a.cpp");
  const auto again = LibraryBuild::choose(root_, {}, hooks());
  ASSERT_TRUE(again.has_value());
  EXPECT_THAT(*again, ElementsAre(stl_));
}

TEST_F(LibraryBuildTest, ByNameWhateverItsState) {
  EXPECT_EQ(run({stl_}), 0);
  const auto named = LibraryBuild::choose(root_, {"owl-stl"}, hooks());
  ASSERT_TRUE(named.has_value());
  EXPECT_THAT(*named, ElementsAre(stl_));
  const auto unknown = LibraryBuild::choose(root_, {"OwlView"}, hooks());
  ASSERT_FALSE(unknown.has_value());
  EXPECT_THAT(unknown.error(), HasSubstr("OwlView is no library"));
}

TEST_F(LibraryBuildTest, OneBeingCompiledIsLeftAloneUntilStopped) {
  fs::create_directories(stl_ / "libs");
  std::ofstream(stl_ / "libs" / ".maestro-pid") << "77\n";
  // The pid is another program's by now.
  g_libraries.cmdline = std::string("firefox\0", 8);
  EXPECT_EQ(state(stl_), LibraryState::kOutdated);
  g_libraries.cmdline = std::string("maestro\0libs\0", 13);
  EXPECT_EQ(state(stl_), LibraryState::kBuilding);
  EXPECT_EQ(run({stl_}), 0);
  EXPECT_THAT(runner_.argvs, IsEmpty());

  LibraryBuild::stop(stl_, hooks());
  EXPECT_THAT(g_libraries.stopped, ElementsAre(77));
  g_libraries.cmdline.clear();
  // Stopped by hand: not started again by itself.
  EXPECT_EQ(state(stl_), LibraryState::kFailed);
}

TEST_F(LibraryBuildTest, TheTabStartsAProcessOfItsOwn) {
  LibraryRuns runs(runner_, "/bin/maestro", hooks());
  EXPECT_EQ(runs.state(stl_), LibraryState::kOutdated);
  EXPECT_FALSE(runs.start({stl_, vkl_}).has_value());
  EXPECT_THAT(runner_.started,
              ElementsAre(ElementsAre("/bin/maestro", "libs", "owl-stl",
                                      "Upper-Level-Vulkan")));
  // Said at once, before the process wrote its pid.
  EXPECT_EQ(runs.state(vkl_), LibraryState::kBuilding);
}

}  // namespace
