// SPDX-License-Identifier: BSD-3-Clause

// A project's sounds to Opus (soundbuild.h; the user, 2026-12-23: "Faz o
// marstro compilar os sons"): what is compiled and what is left alone. No
// ffmpeg runs: the runner writes its file.

#include <PCH.h>
#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "phone.h"
#include "soundbuild.h"

namespace {

namespace fs = std::filesystem;

using maestro::Captured;
using maestro::PhoneAccess;
using maestro::SoundBuild;
using testing::AllOf;
using testing::Contains;
using testing::ElementsAre;
using testing::HasSubstr;

using Argv = std::vector<std::string>;

const PhoneAccess kPc{.on_pc = true, .through_native = false};

// ffmpeg, as it acts: a version, or the file named last.
class FfmpegRunner : public maestro::Runner {
 public:
  bool installed = true;
  bool through_env = false;
  std::string broken;         /**< The sound it can't read. */
  std::vector<Argv> compiled; /**< Each sound's command. */

  std::expected<Captured, std::string> capture(const Argv& given) override {
    Argv argv = given;
    if (argv.front() == "env") {
      through_env = true;
      argv.erase(argv.begin(), std::ranges::find(argv, "ffmpeg"));
    }
    if (!installed) return Captured{127, "not found"};
    if (argv.size() == 2) return Captured{0, "ffmpeg version 8"};
    compiled.push_back(argv);
    std::ofstream(argv.back()) << "opus";
    const bool bad = !broken.empty() &&
                     std::ranges::any_of(argv, [this](const std::string& word) {
                       return word.ends_with(broken);
                     });
    return bad ? Captured{1, "Invalid data found\n"} : Captured{0, ""};
  }
  std::expected<int, std::string> run(const Argv&) override { return 0; }
  std::expected<int, std::string> stream(
      const Argv&, const std::function<void(std::string_view)>&) override {
    return 0;
  }
  std::expected<pid_t, std::string> start(const Argv&) override { return 1; }
  void sleep(int) override {}
};

class SoundBuildTest : public testing::Test {
 protected:
  void SetUp() override {
    root_ = fs::temp_directory_path() /
            std::format("maestro-soundbuild-{}", ::getpid());
    fs::remove_all(root_);
    fs::create_directories(root_);
    root_ = fs::canonical(root_);
  }
  void TearDown() override {
    std::error_code error;
    fs::remove_all(root_, error);
  }
  fs::path file(const std::string& name, std::string_view text = "sound") {
    const fs::path path = root_ / name;
    fs::create_directories(path.parent_path());
    std::ofstream(path) << text;
    return path;
  }
  static std::string text_of(const fs::path& path) {
    std::ifstream in(path);
    return {std::istreambuf_iterator<char>(in), {}};
  }
  // One run; how many sounds ffmpeg was given.
  std::size_t run(std::vector<fs::path> paths, bool again = false,
                  PhoneAccess access = kPc) {
    runner_.compiled.clear();
    out_.str("");
    code_ = SoundBuild(runner_, access, out_).run(paths, again);
    return runner_.compiled.size();
  }

  fs::path root_;
  FfmpegRunner runner_;
  std::ostringstream out_;
  int code_ = -1;
};

TEST_F(SoundBuildTest, EachSoundOnceUntilItChanges) {
  const fs::path click = file("src/sounds/click.mp3");
  file("src/sounds/back.wav");
  EXPECT_EQ(run({root_}), 2U);
  EXPECT_EQ(code_, 0);
  EXPECT_THAT(out_.str(), HasSubstr("2 compiled, 0 current, 0 failed"));
  EXPECT_THAT(runner_.compiled,
              Contains(AllOf(Contains(click.string()), Contains("libopus"),
                             Contains(HasSubstr("silenceremove")))));
  EXPECT_EQ(text_of(root_ / "src/sounds/click.opus"), "opus");
  EXPECT_FALSE(fs::exists(root_ / "src/sounds/click.opus.new"));

  EXPECT_EQ(run({root_}), 0U);
  EXPECT_THAT(out_.str(), HasSubstr("0 compiled, 2 current"));
  EXPECT_EQ(run({root_}, true), 2U);

  fs::last_write_time(click,
                      fs::file_time_type::clock::now() + std::chrono::hours(1));
  EXPECT_EQ(run({root_}), 1U);
}

TEST_F(SoundBuildTest, OnlyTheAppsOwnSounds) {
  const fs::path mine = file("src/sounds/a.mp3");
  const fs::path deep = file("src/sounds/more/b.flac");
  for (const char* other :
       {"tests/music.mp3", "build/sounds/x.mp3", "deps/sounds/x.mp3",
        "src/sounds/a.txt", "src/sounds/done.opus"}) {
    file(other);
  }
  EXPECT_THAT(SoundBuild::sources(root_), ElementsAre(mine, deep));
  EXPECT_THAT(SoundBuild::sources(root_ / "src/sounds/more"),
              ElementsAre(deep));
  // Named, any of them is what was asked for.
  EXPECT_EQ(run({root_ / "tests/music.mp3"}), 1U);
}

TEST_F(SoundBuildTest, AFailureKeepsTheOldOneAndTheOthersGoOn) {
  file("sounds/bad.mp3");
  file("sounds/good.mp3");
  file("sounds/bad.opus", "old");
  runner_.broken = "bad.mp3";
  EXPECT_EQ(run({root_}, true), 2U);
  EXPECT_EQ(code_, 1);
  EXPECT_THAT(out_.str(), HasSubstr("bad.mp3: failed: ffmpeg"));
  EXPECT_THAT(out_.str(), HasSubstr("Invalid data found\n"));
  EXPECT_THAT(out_.str(), HasSubstr("1 compiled, 0 current, 1 failed"));
  EXPECT_EQ(text_of(root_ / "sounds/bad.opus"), "old");
  EXPECT_FALSE(fs::exists(root_ / "sounds/bad.opus.new"));
}

TEST_F(SoundBuildTest, TwoSoundsOfOneNameAreAnError) {
  file("sounds/click.mp3");
  file("sounds/click.wav");
  EXPECT_EQ(run({root_}), 1U);
  EXPECT_EQ(code_, 1);
  EXPECT_THAT(out_.str(), HasSubstr("click.opus is already click.mp3's"));
  // The same one asked for twice is not.
  EXPECT_EQ(run({root_ / "sounds/click.mp3", root_ / "sounds/click.mp3"}, true),
            1U);
  EXPECT_EQ(code_, 0);
}

TEST_F(SoundBuildTest, WhatCantBeCompiledIsSaid) {
  EXPECT_EQ(run({root_}), 0U);
  EXPECT_EQ(code_, 0);
  EXPECT_THAT(out_.str(), HasSubstr("sounds: no .mp3"));

  EXPECT_EQ(run({root_ / "gone", file("notes.txt")}), 0U);
  EXPECT_EQ(code_, 1);
  EXPECT_THAT(out_.str(), HasSubstr("no such file or folder"));
  EXPECT_THAT(out_.str(), HasSubstr("notes.txt: failed: no sound"));

  runner_.installed = false;
  EXPECT_EQ(run({file("sounds/a.mp3")}), 0U);
  EXPECT_EQ(code_, 1);
  EXPECT_THAT(out_.str(), HasSubstr("failed: no ffmpeg"));
}

TEST_F(SoundBuildTest, InTermuxWithItsPath) {
  file("sounds/a.mp3");
  EXPECT_EQ(run({root_}), 1U);
  EXPECT_FALSE(runner_.through_env);
  EXPECT_EQ(
      run({root_}, true, PhoneAccess{.on_pc = false, .through_native = false}),
      1U);
  EXPECT_TRUE(runner_.through_env);
}

}  // namespace
