// SPDX-License-Identifier: BSD-3-Clause

// The checks: the AST made readable, a compile command split and reused,
// the database's own sources through another path, a tool's findings, and
// results kept as they come (test_buildapk.py's SourcesTest, CheckJobsTest
// and AstDumpTest, in C++).

#include <PCH.h>

#include "astdump.h"
#include "cppchecks.h"
#include "lintstep.h"
#include "process.h"

using maestro::AstDump;
using maestro::Captured;
using maestro::check_jobs;
using maestro::CheckSources;
using maestro::CppChecks;
using maestro::LintRequest;
using maestro::LintStep;
using maestro::Runner;
using maestro::shell_split;
using maestro::without_output;
using testing::_;
using testing::ElementsAre;
using testing::HasSubstr;
using testing::Not;

namespace {

namespace fs = std::filesystem;
using Argv = std::vector<std::string>;
using OnLine = std::function<void(std::string_view)>;

// Answers every capture with answer(argv), from any thread; records them.
class ToolRunner : public Runner {
 public:
  std::function<Captured(const Argv&)> answer = [](const Argv&) {
    return Captured{0, ""};
  };
  std::vector<Argv> ran;

  std::expected<int, std::string> run(const Argv&) override { return 0; }
  std::expected<Captured, std::string> capture(const Argv& argv) override {
    const std::scoped_lock guard(lock_);
    ran.push_back(argv);
    const Captured said = answer(argv);
    // An output's tool writes its stdout to the .part after sh's script.
    const auto script = std::ranges::find(argv, "exec \"$@\" > \"$0\"");
    if (said.ok() && script != argv.end() && script + 1 != argv.end()) {
      std::ofstream(*(script + 1)) << "output\n";
    }
    return said;
  }
  std::expected<int, std::string> stream(const Argv& argv,
                                         const OnLine&) override {
    const std::scoped_lock guard(lock_);
    ran.push_back(argv);
    return 0;
  }
  void sleep(int) override {}

 private:
  std::mutex lock_;
};

class Folder : public testing::Test {
 protected:
  Folder()
      : root_(fs::temp_directory_path() /
              ("maestro-checks-" + std::to_string(getpid()))) {
    fs::remove_all(root_);
    fs::create_directories(root_);
  }
  ~Folder() override {
    std::error_code error;
    fs::remove_all(root_, error);
  }
  void write(const fs::path& relative, std::string_view text = "") const {
    fs::create_directories((root_ / relative).parent_path());
    std::ofstream(root_ / relative) << text;
  }
  fs::path root_;
};

TEST(ShellSplitTest, QuotesAndBackslashes) {
  EXPECT_THAT(shell_split(R"(clang++ -DA="b c" 'd e' f\ g  -c x.cpp)"),
              ElementsAre("clang++", "-DA=b c", "d e", "f g", "-c", "x.cpp"));
  EXPECT_THAT(without_output(shell_split(
                  "ccache clang++ -MD -MT a.o -MF a.d -I. -o a.o -c a.cpp")),
              ElementsAre("clang++", "-I.", "a.cpp"));
}

TEST(CheckJobsTest, FilesAtOnceByTheFreeMemory) {
  for (const auto [free, jobs] :
       {std::pair{0, 1}, {1199, 1}, {1900, 2}, {2100, 2}, {9000, 3}}) {
    EXPECT_EQ(check_jobs(free), jobs) << free;
  }
}

TEST_F(Folder, ADatabaseThroughAnotherPathToTheProject) {
  const fs::path real = root_ / "project";
  write("project/src/a.cpp", "#include \"a.h\"\n");
  write("project/src/a.h", "#include \"b.h\"\n");
  write("project/src/b.h");
  fs::create_directory_symlink(real, root_ / "link");
  write("project/build/compile_commands.json",
        std::format(R"([{{"directory": "{}", "file": "../src/a.cpp",)"
                    R"( "command": "ccache clang++ -c ../src/a.cpp -o a.o"}}])",
                    (root_ / "link/build").string()));
  auto sources = CheckSources::read(real / "build", real, root_ / "home");
  ASSERT_TRUE(sources) << sources.error();
  ASSERT_EQ(sources->entries().size(), 1U);
  EXPECT_EQ(fs::path(sources->entries().begin()->first).filename(), "a.cpp");
  EXPECT_EQ(sources->headers().size(), 2U);
  const std::string a = sources->entries().begin()->first;
  EXPECT_EQ(sources->includes(a).size(), 2U);  // a.h, then b.h through it.
  EXPECT_EQ(sources->tool("clangd"), "clangd");
  // Three checks for the source, one for each header, and an AST.
  const auto jobs = sources->jobs(true, {"ast"});
  EXPECT_EQ(jobs.size(), 6U);
  EXPECT_TRUE(std::ranges::any_of(jobs, [](const maestro::CheckJob& job) {
    return job.kind == "ast" && job.output.ends_with("/lint/ast/src/a.cpp.txt");
  }));
}

TEST_F(Folder, TheBuildsOwnLlvmWhenTermuxKeepsIt) {
  write("src/a.cpp");
  write("build/compile_commands.json", "[]");
  write("build/CMakeFiles/4.1.0/CMakeCXXCompiler.cmake",
        "set(CMAKE_CXX_COMPILER_VERSION \"22.1.8\")\n");
  fs::create_directories(root_ / "home/llvm-22/bin");
  auto sources = CheckSources::read(root_ / "build", root_, root_ / "home");
  ASSERT_TRUE(sources);
  EXPECT_EQ(sources->tool("clang-tidy"),
            (root_ / "home/llvm-22/bin/clang-tidy").string());
}

TEST_F(Folder, FindingsOnlyOfTheProjectsFiles) {
  write("build/compile_commands.json", "[]");
  auto sources = CheckSources::read(root_ / "build", root_, root_ / "home");
  ASSERT_TRUE(sources);
  const std::string src = sources->src();
  EXPECT_THAT(
      sources->findings("clang-tidy", 1,
                        src + "a.cpp:3:4: warning: x [misc]\n"
                              "/qt/qobject.h:1:2: warning: y [misc]\n"
                              "b.cpp:5:6: error: z\nnote: here\n"),
      ElementsAre(src + "a.cpp:3:4: warning: x [misc]", "b.cpp:5:6: error: z"));
  EXPECT_THAT(sources->findings("clangd", 0,
                                "I[1] ok\nE[12:00] [unused-includes] Line 3: "
                                "x.h\nE[12:01] something else\n"),
              ElementsAre("[unused-includes] Line 3: x.h"));
  EXPECT_THAT(sources->findings("clang-check", 1, ""),
              ElementsAre("clang-check exited with 1"));
  EXPECT_TRUE(sources->findings("ast", 0, "noise").empty());
}

TEST_F(Folder, ResultsKeptAsTheyComeAndNotRunAgain) {
  write("src/a.cpp");
  write("src/b.cpp");
  write("build/compile_commands.json",
        std::format(R"([{{"directory": "{0}", "file": "../src/a.cpp",)"
                    R"( "command": "clang++ -c ../src/a.cpp -o a.o"}},)"
                    R"({{"directory": "{0}", "file": "../src/b.cpp",)"
                    R"( "command": "clang++ -c ../src/b.cpp -o b.o"}}])",
                    (root_ / "build").string()));
  ToolRunner runner;
  // Killed by a signal at the second file (lmkd): the first is kept.
  runner.answer = [&runner](const Argv&) {
    return Captured{runner.ran.size() > 1 ? 137 : 0, ""};
  };
  const auto read = [&] {
    return CheckSources::read(root_ / "build", root_, root_ / "home").value();
  };
  std::ostringstream out;
  EXPECT_FALSE(CppChecks(runner, read(), false, {"ir"}, {}, false)
                   .run(1, 0, out)
                   .has_value());
  EXPECT_TRUE(fs::exists(root_ / "build/lint/state.json"));
  // Again: only the second runs, and nothing is found.
  runner.ran.clear();
  runner.answer = [](const Argv&) { return Captured{0, ""}; };
  std::ostringstream again;
  EXPECT_EQ(
      CppChecks(runner, read(), false, {"ir"}, {}, false).run(2, 0, again), 0);
  EXPECT_THAT(again.str(), HasSubstr("1 to do, 1 unchanged"));
  ASSERT_EQ(runner.ran.size(), 1U);
  // Its stdout to the output's .part, in the entry's folder.
  EXPECT_THAT(runner.ran[0],
              testing::IsSupersetOf({std::string("-C"), std::string("sh")}));
  EXPECT_THAT(again.str(), HasSubstr("checks: nothing found"));
}

TEST_F(Folder, LintNeedsABuildFirst) {
  ToolRunner runner;
  std::ostringstream out;
  LintRequest request;
  request.check = true;
  EXPECT_FALSE(LintStep(runner, root_, "build/build-no-op", root_ / "home")
                   .run(request, out));
  EXPECT_THAT(out.str(), HasSubstr("build it first"));
  // Nothing asked: nothing to do.
  EXPECT_TRUE(LintStep(runner, root_, "build/build-no-op", root_ / "home")
                  .run({}, out));
  EXPECT_TRUE(runner.ran.empty());
}

TEST_F(Folder, AstDumpKeepsTheFilesOwnDeclarations) {
  const std::string src = (root_ / "src").string();
  const std::string qt = "/qt/include/QtCore/qobject.h";
  std::istringstream dump(std::format(
      "TranslationUnitDecl 0x1 <<invalid sloc>> <invalid sloc>\n"
      "|-CXXRecordDecl 0x2 <{1}:10:1, line:20:1> line:10:7 class QObject\n"
      "|-CXXRecordDecl 0x3 <{0}/a.h:3:1, line:9:1> line:3:7 class A\n"
      "| |-AccessSpecDecl 0x4 </qt/include/QtCore/qtmetamacros.h:139:18> "
      "public\n"
      "| |-VarDecl 0x5 <line:143:5> col:30 staticMetaObject\n"
      "| `-CXXMethodDecl 0x6 <{0}/a.h:5:3, col:20> col:8 run 'void ()'\n"
      "|-FunctionDecl 0x7 prev 0x6 <line:12:1, col:9> col:6 helper\n"
      "|-FunctionDecl 0x8 <{0}/a.cpp:4:1, line:6:1> line:4:9 A::run\n"
      "| `-CompoundStmt 0x9 <col:15, line:6:1>\n"
      "`-CXXRecordDecl 0xa <{0}/b.h:1:1> col:7 class B\n",
      src, qt));
  std::ostringstream out;
  EXPECT_EQ(AstDump(root_ / "src/a.cpp", root_).filter(dump, out), 3);
  const std::string text = out.str();
  EXPECT_THAT(text, HasSubstr("class A"));
  EXPECT_THAT(text, HasSubstr("<src/a.h:3:1, line:9:1>"));
  EXPECT_THAT(text, HasSubstr("run 'void ()'"));
  EXPECT_THAT(text, HasSubstr("helper"));
  EXPECT_THAT(text, HasSubstr("<src/a.cpp:4:1, line:6:1>"));
  EXPECT_THAT(text, Not(HasSubstr("QObject")));
  EXPECT_THAT(text, Not(HasSubstr("staticMetaObject")));
  EXPECT_THAT(text, Not(HasSubstr("class B")));
  EXPECT_THAT(text, Not(HasSubstr("0x")));
}

}  // namespace
