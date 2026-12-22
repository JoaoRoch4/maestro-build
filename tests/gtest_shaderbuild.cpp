// SPDX-License-Identifier: BSD-3-Clause

// A project's shaders to SPIR-V (shaderbuild.h; the user, 2026-12-22: "Faz o
// maestro compilar glsl hlsl e slang"): what is compiled, by which compiler,
// and what is left alone. No compiler runs: the runner writes their files.

#include <PCH.h>
#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "options.h"
#include "phone.h"
#include "shaderbuild.h"

namespace {

namespace fs = std::filesystem;

using maestro::Captured;
using maestro::PhoneAccess;
using maestro::ShaderBuild;
using testing::ElementsAre;
using testing::HasSubstr;
using testing::IsEmpty;
using testing::Not;

using Argv = std::vector<std::string>;

const PhoneAccess kPc{.on_pc = true, .through_native = false};

// The compilers installed, as they act: a version, or a .spv and the list of
// what it was made of.
class CompilerRunner : public maestro::Runner {
 public:
  std::set<std::string> installed = {"glslangValidator", "dxc", "slangc"};
  std::string version = "v1";
  std::string broken; /**< The source whose compile fails. */
  std::map<std::string, std::vector<std::string>> includes;
  std::vector<Argv> compiled; /**< Each compile, its version asks left out. */
  std::string says;           /**< What a compile that goes well prints. */

  std::expected<Captured, std::string> capture(const Argv& given) override {
    Argv argv = given;
    // Termux's PATH in front: env PATH=... program.
    if (argv.front() == "env") {
      through_env = true;
      argv.erase(argv.begin(),
                 std::ranges::find_if(argv, [](const std::string& word) {
                   return word != "env" && !word.contains('=');
                 }));
    }
    if (!installed.contains(argv.front())) return Captured{127, "not found"};
    if (argv.size() == 2) return Captured{0, version};
    compiled.push_back(argv);
    if (argv.front() == "spirv-val") return Captured{valid ? 0 : 1, "invalid"};
    const auto source = std::ranges::find_if(argv, [](const std::string& word) {
      return word.starts_with('/') && !word.contains("/spv/");
    });
    if (!broken.empty() && source->contains(broken)) {
      return Captured{2, "error: line 3\n"};
    }
    const std::string output = after(argv, {"-o", "-Fo"});
    const std::string depfile = after(argv, {"--depfile", "-depfile", "-MF"});
    if (!output.empty()) std::ofstream(output) << "spirv";
    if (!depfile.empty()) {
      // As glslc and dxc write it, a space in a name left bare.
      std::ofstream list(depfile);
      list << "a.spv: " << *source;
      for (const std::string& file : includes[*source]) {
        list << " \\\n " << file;
      }
      list << '\n';
    }
    return Captured{0, says};
  }
  std::expected<int, std::string> run(const Argv&) override { return 0; }
  std::expected<int, std::string> stream(
      const Argv&, const std::function<void(std::string_view)>&) override {
    return 0;
  }
  std::expected<pid_t, std::string> start(const Argv&) override { return 1; }
  void sleep(int) override {}

  bool valid = true;
  bool through_env = false;

 private:
  static std::string after(const Argv& argv,
                           std::initializer_list<std::string_view> options) {
    for (const std::string_view option : options) {
      const auto at = std::ranges::find(argv, option);
      if (at != argv.end() && at + 1 != argv.end()) return *(at + 1);
    }
    return {};
  }
};

class ShaderBuildTest : public testing::Test {
 protected:
  void SetUp() override {
    root_ = fs::temp_directory_path() /
            std::format("maestro-shaderbuild-{}", ::getpid());
    fs::remove_all(root_);
    fs::create_directories(root_);
    root_ = fs::canonical(root_);
    for (const char* name : {"VKC_GLSLANG", "VKC_DXC", "VKC_SLANGC"}) {
      ::unsetenv(name);
    }
  }
  void TearDown() override {
    std::error_code error;
    fs::remove_all(root_, error);
  }
  fs::path file(const std::string& name, std::string_view text = "void f();") {
    const fs::path path = root_ / name;
    fs::create_directories(path.parent_path());
    std::ofstream(path) << text;
    return path;
  }
  // file changed, after everything made so far.
  static void touch(const fs::path& path) {
    fs::last_write_time(
        path, fs::file_time_type::clock::now() + std::chrono::hours(1));
  }
  // One run, with a ShaderBuild of its own as each maestro has; the compiles.
  std::vector<std::string> run(std::vector<fs::path> paths, bool again = false,
                               PhoneAccess access = kPc) {
    runner_.compiled.clear();
    out_.str("");
    code_ = ShaderBuild(runner_, access, out_).run(paths, again);
    std::vector<std::string> lines;
    for (const Argv& argv : runner_.compiled) {
      std::string line = maestro::shell_join(argv);
      for (std::size_t at;
           (at = line.find(root_.string() + "/")) != std::string::npos;) {
        line.erase(at, root_.string().size() + 1);
      }
      lines.push_back(std::move(line));
    }
    return lines;
  }

  fs::path root_;
  CompilerRunner runner_;
  std::ostringstream out_;
  int code_ = -1;
};

TEST_F(ShaderBuildTest, EachLanguageWithItsCompilerOnceUntilSomethingChanges) {
  file("fx/blur.comp.glsl");
  file("fx/tone.frag.hlsl");
  file("sky.slang", "[shader(\"vertex\")] float4 v() { return 0; }");
  EXPECT_THAT(
      run({root_}),
      ElementsAre(
          "glslangValidator -V --target-env vulkan1.3 -S comp --depfile "
          "fx/spv/blur.comp.glsl.spv.d -o fx/spv/blur.comp.glsl.spv "
          "fx/blur.comp.glsl",
          "dxc -spirv -fspv-target-env=vulkan1.3 -T ps_6_0 -E main -Fo "
          "fx/spv/tone.frag.hlsl.spv fx/tone.frag.hlsl",
          "dxc -spirv -fspv-target-env=vulkan1.3 -T ps_6_0 -E main -MF "
          "fx/spv/tone.frag.hlsl.spv.d fx/tone.frag.hlsl",
          "slangc sky.slang -target spirv -profile spirv_1_6 "
          "-fvk-use-entrypoint-name -depfile spv/sky.slang.spv.d -o "
          "spv/sky.slang.spv"));
  EXPECT_EQ(code_, 0);
  EXPECT_THAT(out_.str(), HasSubstr("3 compiled, 0 current"));

  EXPECT_THAT(run({root_}), IsEmpty());
  EXPECT_THAT(out_.str(), HasSubstr("0 compiled, 3 current"));

  // -c, and a compiler of another version, make them all again.
  EXPECT_EQ(run({root_}, true).size(), 4U);
  runner_.version = "v2";
  EXPECT_EQ(run({root_}).size(), 4U);
  EXPECT_THAT(run({root_}), IsEmpty());
}

TEST_F(ShaderBuildTest, WhatItIncludesCountsEvenWithASpaceInItsName) {
  const fs::path user = file("a b/user.comp.glsl");
  const fs::path shared = file("a b/shared part.glsl");
  file("other.comp.glsl");
  runner_.includes[user.string()] = {shared.string()};
  EXPECT_EQ(run({root_}).size(), 2U);
  EXPECT_THAT(out_.str(), HasSubstr("1 only included"));
  EXPECT_THAT(run({root_}), IsEmpty());

  touch(shared);
  EXPECT_THAT(run({root_}), ElementsAre(HasSubstr("user.comp.glsl")));
  // It is dated in the future: put back, so only its absence speaks.
  fs::last_write_time(shared, fs::last_write_time(user));
  EXPECT_THAT(run({root_}), IsEmpty());
  fs::remove(shared);
  EXPECT_THAT(run({root_}), ElementsAre(HasSubstr("user.comp.glsl")));
}

TEST_F(ShaderBuildTest, TheNextCompilerOfTheLanguageWhenOneIsMissing) {
  file("a.comp.glsl");
  file("b.mesh.hlsl");
  file("c.slang");
  EXPECT_THAT(run({root_}), Contains(HasSubstr("-T ms_6_5")));

  runner_.installed = {"glslang", "slangc"};
  EXPECT_THAT(run({root_}, true),
              ElementsAre(HasSubstr("glslang -V --target-env"),
                          HasSubstr("glslang -V -D -e main --target-env"),
                          HasSubstr("slangc ")));

  // Termux's shaderc, and nothing for Slang: the others are still made.
  runner_.installed = {"glslc"};
  EXPECT_THAT(
      run({root_}, true),
      ElementsAre("glslc --target-env=vulkan1.3 -fshader-stage=comp -MD -MF "
                  "spv/a.comp.glsl.spv.d -o spv/a.comp.glsl.spv a.comp.glsl",
                  "glslc -x hlsl -fentry-point=main --target-env=vulkan1.3 "
                  "-fshader-stage=mesh -MD -MF spv/b.mesh.hlsl.spv.d -o "
                  "spv/b.mesh.hlsl.spv b.mesh.hlsl"));
  EXPECT_EQ(code_, 1);
  EXPECT_THAT(out_.str(), HasSubstr("c.slang: failed: no slangc"));
}

TEST_F(ShaderBuildTest, VkcsVariableNamesTheCompiler) {
  file("c.slang");
  runner_.installed = {"/opt/slang/slangc"};
  ::setenv("VKC_SLANGC", "/opt/slang/slangc", 1);
  EXPECT_THAT(run({root_}), ElementsAre(HasSubstr("/opt/slang/slangc ")));
  ::setenv("VKC_SLANGC", "/gone/slangc", 1);
  EXPECT_THAT(run({root_}), IsEmpty());
  EXPECT_THAT(out_.str(), HasSubstr("$VKC_SLANGC (/gone/slangc) doesn't run"));
  ::unsetenv("VKC_SLANGC");
}

TEST_F(ShaderBuildTest, AFailureLosesItsOldSpvAndTheOthersGoOn) {
  const fs::path bad = file("bad.comp.glsl");
  file("good.comp.glsl");
  EXPECT_EQ(run({root_}).size(), 2U);
  touch(bad);
  runner_.broken = "bad.comp";
  EXPECT_EQ(run({root_}, true).size(), 2U);
  EXPECT_EQ(code_, 1);
  EXPECT_THAT(out_.str(), HasSubstr("bad.comp.glsl: failed: glslangValidator"));
  EXPECT_THAT(out_.str(), HasSubstr("error: line 3\n"));
  EXPECT_THAT(out_.str(), HasSubstr("1 compiled, 0 current"));
  for (const char* left : {"", ".d", ".cmd"}) {
    EXPECT_FALSE(
        fs::exists(root_ / "spv" / std::format("bad.comp.glsl.spv{}", left)));
  }
  EXPECT_TRUE(fs::exists(root_ / "spv/good.comp.glsl.spv"));
  // Still broken: tried again, not taken as current.
  EXPECT_EQ(run({root_}).size(), 1U);
}

TEST_F(ShaderBuildTest, ASpirvValChecksEachOne) {
  file("a.comp.glsl");
  runner_.installed.insert("spirv-val");
  EXPECT_THAT(run({root_}), ElementsAre(HasSubstr("glslangValidator"),
                                        "spirv-val --target-env vulkan1.3 "
                                        "spv/a.comp.glsl.spv"));
  EXPECT_EQ(code_, 0);
  runner_.valid = false;
  EXPECT_EQ(run({root_}, true).size(), 2U);
  EXPECT_EQ(code_, 1);
  EXPECT_FALSE(fs::exists(root_ / "spv/a.comp.glsl.spv"));
}

TEST_F(ShaderBuildTest, OnlyTheProjectsOwnShaders) {
  const fs::path mine = file("src/a.slang");
  for (const char* other :
       {"deps/x.slang", "build/x.slang", "build-termux/x.slang", ".git/x.slang",
        "node_modules/p/x.slang", "external/x.slang", "spv/x.slang",
        "src/glass.frag", "src/readme.md"}) {
    file(other);
  }
  EXPECT_THAT(ShaderBuild::sources(root_), ElementsAre(mine));
  // Named, any of them is what was asked for.
  EXPECT_EQ(run({root_ / "deps"}).size(), 1U);
  EXPECT_THAT(run({root_ / "src/glass.frag"}),
              ElementsAre(HasSubstr("-S frag")));
}

TEST_F(ShaderBuildTest, FilesWithNoSpvOfTheirOwn) {
  const fs::path common = file("common.glsl");
  file("math.slang", "// not a [shader(\"x\")]\nmodule math;\nint two;\n");
  EXPECT_THAT(run({root_}), IsEmpty());
  EXPECT_EQ(code_, 0);
  EXPECT_THAT(out_.str(), HasSubstr("2 only included"));
  // Asked for by name, a GLSL file has to say its stage.
  EXPECT_THAT(run({common, root_ / "src/none", file("notes.txt")}), IsEmpty());
  EXPECT_EQ(code_, 1);
  EXPECT_THAT(out_.str(), HasSubstr("its name has no stage"));
  EXPECT_THAT(out_.str(), HasSubstr("no such file or folder"));
  EXPECT_THAT(out_.str(), HasSubstr("notes.txt: failed: no shader"));
}

TEST_F(ShaderBuildTest, AModuleWithAShaderIsCompiled) {
  file("m.slang", "module m;\n[shader(\"compute\")] void go() {}\n");
  EXPECT_EQ(run({root_}).size(), 1U);
}

TEST_F(ShaderBuildTest, WarningsAreShownAndTheRestIsNot) {
  file("a.comp.glsl");
  runner_.says = "/tmp/a.comp.glsl\nWARNING: 0:3: old\n";
  EXPECT_EQ(run({root_}).size(), 1U);
  EXPECT_THAT(out_.str(), HasSubstr("WARNING: 0:3: old\n"));
  EXPECT_THAT(out_.str(), Not(HasSubstr("/tmp/a.comp.glsl\n")));
}

TEST_F(ShaderBuildTest, NothingToCompileIsNoFailure) {
  EXPECT_THAT(run({root_}), IsEmpty());
  EXPECT_EQ(code_, 0);
  EXPECT_THAT(out_.str(), HasSubstr("no .glsl, .hlsl or .slang there"));
}

TEST_F(ShaderBuildTest, InTermuxWithItsPath) {
  file("a.comp.glsl");
  EXPECT_EQ(run({root_}).size(), 1U);
  EXPECT_FALSE(runner_.through_env);
  run({root_}, true, PhoneAccess{.on_pc = false, .through_native = false});
  EXPECT_TRUE(runner_.through_env);
  EXPECT_EQ(code_, 0);
}

}  // namespace
