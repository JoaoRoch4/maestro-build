// SPDX-License-Identifier: BSD-3-Clause

#include <PCH.h>

#include "commands.h"
#include "host.h"
#include "process.h"
#include "project.h"
#include "settings.h"

namespace fs = std::filesystem;
using maestro::Build;
using maestro::ChangeProject;
using maestro::Command;
using maestro::Config;
using maestro::config_file;
using maestro::find_project;
using maestro::Host;
using maestro::known_projects;
using maestro::load_config;
using maestro::npm_scripts;
using maestro::parse_line;
using maestro::project_kind;
using maestro::ProjectKind;
using maestro::Repeat;
using maestro::RepeatBuild;
using maestro::resolve_project;
using maestro::run_foreground;
using maestro::run_lines;
using maestro::RunTests;
using maestro::save_config;
using maestro::Simple;
using maestro::TestWhere;
using maestro::Word;

namespace {

// A folder of its own under the temp dir, removed with it.
class Scratch {
 public:
  explicit Scratch(std::string_view name)
      : root_(fs::temp_directory_path() /
              std::format("maestro-test-{}-{}", name, ::getpid())) {
    fs::remove_all(root_);
    fs::create_directories(root_);
  }
  ~Scratch() {
    std::error_code error;
    fs::remove_all(root_, error);
  }
  Scratch(const Scratch&) = delete;
  Scratch& operator=(const Scratch&) = delete;

  const fs::path& root() const { return root_; }

  // A project as find_project() knows one: presets and a .git.
  fs::path project(std::string_view name) const {
    const fs::path folder = root_ / name;
    fs::create_directories(folder / ".git");
    std::ofstream(folder / "CMakePresets.json") << "{}\n";
    return fs::canonical(folder);
  }

  // A TypeScript project (the userscript's): a package.json whose scripts
  // are these, and a .git.
  fs::path npm_project(std::string_view name, std::string_view scripts) const {
    const fs::path folder = root_ / name;
    fs::create_directories(folder / ".git");
    std::ofstream(folder / "package.json")
        << std::format(R"({{"name": "x", "scripts": {{{}}}}})", scripts)
        << "\n";
    return fs::canonical(folder);
  }

 private:
  fs::path root_;
};

std::vector<Command> line(std::vector<std::string> args) {
  auto result = parse_line(args);
  INFO((result ? std::string() : result.error()));
  REQUIRE(result.has_value());
  return *result;
}

std::string line_error(std::vector<std::string> args) {
  auto result = parse_line(args);
  REQUIRE_FALSE(result.has_value());
  return result.error();
}

}  // namespace

TEST_CASE("the config file: XDG_CONFIG_HOME, else ~/.config", "[project]") {
  CHECK(config_file("/x", "/h") == fs::path("/x/maestro/maestro.yaml"));
  CHECK(config_file("", "/h") == fs::path("/h/.config/maestro/maestro.yaml"));
  CHECK(config_file(nullptr, "/h") ==
        fs::path("/h/.config/maestro/maestro.yaml"));
}

TEST_CASE("the project: the first folder up with presets and a .git",
          "[project]") {
  Scratch scratch("find");
  const fs::path app = scratch.project("app");
  // A folder with presets of its own but no .git (OwlView's buildInteractive/,
  // where maestro began): the app's root is found.
  fs::create_directories(app / "maestro" / "src");
  std::ofstream(app / "maestro" / "CMakePresets.json") << "{}\n";
  CHECK(find_project(app) == app);
  CHECK(find_project(app / "maestro" / "src") == app);
  // A worktree's .git is a file.
  const fs::path tree = scratch.root() / "tree";
  fs::create_directories(tree);
  std::ofstream(tree / ".git") << "gitdir: elsewhere\n";
  std::ofstream(tree / "CMakePresets.json") << "{}\n";
  CHECK(find_project(tree) == fs::canonical(tree));

  const fs::path loose = scratch.root() / "loose";
  fs::create_directories(loose);
  REQUIRE_FALSE(find_project(loose).has_value());
  CHECK(find_project(loose).error().contains("is not in a project"));
  CHECK(find_project(scratch.root() / "none")
            .error()
            .contains("is not a folder"));
}

TEST_CASE("maestro's own tree is never the project it builds", "[project]") {
  // maestro-build has presets and a .git as any project has (2026-12-03,
  // when it left the app's repo): from inside it, maestro looks further up.
  CHECK(maestro::maestro_source() == fs::path(MAESTRO_SOURCE_DIR));
  Scratch scratch("self");
  const fs::path app = scratch.project("app");
  const fs::path inside = scratch.project("app/tools/maestro-build");
  fs::create_directories(inside / "src");
  CHECK(find_project(inside, inside) == app);
  CHECK(find_project(inside / "src", inside) == app);
  // Another tree with presets and a .git is still a project.
  CHECK(find_project(inside, app / "elsewhere") == inside);

  const fs::path alone = scratch.project("alone");
  REQUIRE_FALSE(find_project(alone, alone).has_value());
  CHECK(find_project(alone, alone).error().contains("maestro's own"));
}

TEST_CASE("a maestro built elsewhere finds the phone's checkout", "[project]") {
  // The cloud's (maestro-termux.yml): its source folder is the runner's.
  Scratch scratch("checkout");
  const fs::path containers = scratch.root() / "containers";
  const fs::path runner = scratch.root() / "runner";
  // Neither here: what it was built from, for the message that names it.
  CHECK(maestro::checkout_of(runner, containers) == runner);

  const fs::path fedora = containers / "fedora" / "rootfs";
  fs::create_directories(fedora / "home" / "ana" / "projects" / "OwlView");
  CHECK(maestro::checkout_of(runner, containers) == runner);
  const auto checkout = [](const fs::path& home) {
    const fs::path folder = home / "projects" / "maestro-build";
    fs::create_directories(folder);
    std::ofstream(folder / "CMakePresets.json") << "{}\n";
    return folder;
  };
  const fs::path root = checkout(fedora / "root");
  CHECK(maestro::checkout_of(runner, containers) == root);
  // A user's before root's.
  const fs::path user = checkout(fedora / "home" / "joao");
  CHECK(maestro::checkout_of(runner, containers) == user);
  // Built here: its own folder, whatever else there is.
  fs::create_directories(runner);
  CHECK(maestro::checkout_of(runner, containers) == runner);
}

TEST_CASE("a project's kind: CMake presets, or npm with a build script",
          "[project]") {
  // The user, 2026-12-22: "Faz o maestro compilar o ts do ibh".
  Scratch scratch("kind");
  CHECK(project_kind(scratch.project("app")) == ProjectKind::kCMake);
  const fs::path script =
      scratch.npm_project("script", R"("build": "node b.mts", "check": "c")");
  CHECK(project_kind(script) == ProjectKind::kNpm);
  // No build script: nothing for maestro to run.
  CHECK(project_kind(scratch.npm_project("lib", R"("test": "t")")) ==
        ProjectKind::kNone);
  // No .git: a package of a project (OwlView's src/ts), not one.
  const fs::path inner = scratch.root() / "app" / "src" / "ts";
  fs::create_directories(inner);
  std::ofstream(inner / "package.json") << R"({"scripts": {"build": "b"}})";
  CHECK(project_kind(inner) == ProjectKind::kNone);
  CHECK(find_project(inner) == scratch.root() / "app");
  // Unreadable JSON is no project.
  fs::create_directories(scratch.root() / "bad" / ".git");
  std::ofstream(scratch.root() / "bad" / "package.json") << "{ not json";
  CHECK(project_kind(scratch.root() / "bad") == ProjectKind::kNone);
  CHECK(project_kind(scratch.root() / "none") == ProjectKind::kNone);

  // An npm project is a project: found from inside it.
  fs::create_directories(script / "src" / "core");
  CHECK(find_project(script / "src" / "core") == script);
  CHECK(npm_scripts(script) == std::vector<std::string>{"build", "check"});
  CHECK(npm_scripts(scratch.root() / "none").empty());
}

TEST_CASE("the projects beside the current one, by name, maestro marked",
          "[project]") {
  Scratch scratch("known");
  const fs::path owl = scratch.project("OwlView");
  const fs::path ibh =
      scratch.npm_project("ImageBoardHelper", R"("build": "b", "check": "c")");
  const fs::path self = scratch.project("maestro-build");
  fs::create_directories(scratch.root() / "archive");  // No project.
  std::ofstream(scratch.root() / "notes.txt") << "x\n";
  const auto known = known_projects(scratch.root(), self);
  REQUIRE(known.size() == 3);
  CHECK(known[0].name == "ImageBoardHelper");
  CHECK(known[0].path == ibh);
  CHECK(known[0].kind == ProjectKind::kNpm);
  CHECK(known[1].name == "OwlView");
  CHECK(known[1].path == owl);
  CHECK(known[1].kind == ProjectKind::kCMake);
  // maestro's own tree: built by maestro self, never the project.
  CHECK(known[2].name == "maestro-build");
  CHECK(known[2].kind == ProjectKind::kMaestro);
  CHECK(known_projects(scratch.root() / "none", self).empty());
}

TEST_CASE("change proj -C: a path, ~, or a folder beside the project",
          "[project]") {
  Scratch scratch("resolve");
  const fs::path app = scratch.project("app");
  const fs::path other = scratch.project("other");
  const fs::path root = fs::canonical(scratch.root());
  // A path, relative to where maestro started, or absolute.
  CHECK(resolve_project("other", root, "/h", fs::path()) == other);
  CHECK(resolve_project(other.string(), "/", "/h", app) == other);
  // ~ is home.
  CHECK(resolve_project("~/app", "/", root.string(), fs::path()) == app);
  // A bare name not found here: the folder of that name beside the project.
  CHECK(resolve_project("other", "/", "/h", app) == other);
  // Not a folder, or not a project.
  CHECK(resolve_project("nothing", root, "/h", app)
            .error()
            .starts_with("no folder"));
  CHECK_FALSE(resolve_project("", root, "/h", app).has_value());
}

TEST_CASE("the config: the project and the last build, read back whole",
          "[project]") {
  Scratch scratch("config");
  // Its folder is created on the first save.
  const fs::path file = scratch.root() / "config" / "maestro" / "maestro.yaml";
  REQUIRE(load_config(file) == Config{});
  const Config config{.project = "/p",
                      .last = {.project = "/q", .args = {"max", "log"}}};
  REQUIRE_FALSE(save_config(file, config).has_value());
  CHECK(load_config(file) == config);
}

TEST_CASE("one line, several commands, each with its own letters",
          "[commands]") {
  using Commands = std::vector<Command>;
  // The build's options alone, as before.
  CHECK(line({"max", "log"}) == Commands{Build{{"max", "log"}}});
  CHECK(line({"-xb"}) == Commands{Build{{"-xb"}}});
  // build and B are the same.
  CHECK(line({"build"}) == Commands{Build{}});
  CHECK(line({"B", "-x"}) == Commands{Build{{"-x"}}});
  CHECK(line({"build", "max"}) == line({"B", "max"}));
  // change proj, its -C a folder.
  CHECK(line({"change", "proj", "-C", "x"}) == Commands{ChangeProject{"x"}});
  CHECK(line({"change", "project", "-Cx"}) == Commands{ChangeProject{"x"}});
  CHECK(line({"change", "proj", "--directory=x"}) ==
        Commands{ChangeProject{"x"}});
  CHECK(line({"change", "proj", "x"}) == Commands{ChangeProject{"x"}});
  CHECK(line({"change", "proj"}) == Commands{ChangeProject{}});
  // again: -C (the default) this project's, -L the last anywhere.
  CHECK(line({"again"}) == Commands{RepeatBuild{}});
  CHECK(line({"again", "-C"}) == Commands{RepeatBuild{Repeat::kCurrent}});
  CHECK(line({"again", "last"}) == Commands{RepeatBuild{Repeat::kLast}});
  CHECK(line({"again", "-L"}) == Commands{RepeatBuild{Repeat::kLast}});
  // Several on one line, in order; a build's -C is --check.
  CHECK(line({"change", "proj", "-C", "x", "again", "-L"}) ==
        Commands{ChangeProject{"x"}, RepeatBuild{Repeat::kLast}});
  CHECK(line({"max", "change", "proj", "x", "B", "-C"}) ==
        Commands{Build{{"max"}}, ChangeProject{"x"}, Build{{"-C"}}});
  // An option waiting for its value takes a command word as it.
  CHECK(line({"only", "B", "again"}) ==
        Commands{Build{{"only", "B"}}, RepeatBuild{}});
  CHECK(line({"-xo", "again"}) == Commands{Build{{"-xo", "again"}}});
  // The words that were buildApk.py's options (the user: "tail vira
  // keyword"), and -h/--help as help.
  CHECK(line({"tail"}) == Commands{Simple{Word::kTail}});
  CHECK(line({"stop"}) == Commands{Simple{Word::kStop}});
  CHECK(line({"unfreeze"}) == Commands{Simple{Word::kUnfreeze}});
  CHECK(line({"mcp"}) == Commands{Simple{Word::kMcp}});
  CHECK(line({"clock"}) == Commands{Simple{Word::kClock}});
  CHECK(line({"usage"}) == Commands{Simple{Word::kUsage}});
  CHECK(line({"-h"}) == Commands{Simple{Word::kHelp}});
  CHECK(line({"--help"}) == line({"help"}));
  // help's topic is a word of its own (the user, 2026-12-07: "registra isso
  // no maestro help adb"), by any of help's names, and chains like the rest.
  CHECK(line({"help", "adb"}) == Commands{Simple{Word::kHelpAdb}});
  CHECK(line({"-h", "adb"}) == line({"help", "adb"}));
  CHECK(line({"help", "adb", "B", "-x"}) ==
        Commands{Simple{Word::kHelpAdb}, Build{{"-x"}}});
  // Every command word, through the table that replaced the ladder of ifs.
  CHECK(line({"change", "proj", "x", "again", "B", "-x", "test", "tail"}) ==
        Commands{ChangeProject{"x"}, RepeatBuild{}, Build{{"-x"}}, RunTests{},
                 Simple{Word::kTail}});
  CHECK(line({"build", "-x", "pair", "123456"}) ==
        Commands{Build{{"-x"}},
                 maestro::StepRun{.name = "pair", .args = {"123456"}}});
  // A word ends a build's options, as the others do; -T is the tests.
  CHECK(line({"B", "-xT", "tail"}) ==
        Commands{Build{{"-xT"}}, Simple{Word::kTail}});
  CHECK(line({"stop", "B", "-x"}) ==
        Commands{Simple{Word::kStop}, Build{{"-x"}}});
}

TEST_CASE("test: the cloud's Tests run, or here with -l and -R", "[commands]") {
  using Commands = std::vector<Command>;
  const RunTests cloud;
  const RunTests here{.where = TestWhere::kLocal, .only = std::nullopt};
  CHECK(line({"test"}) == Commands{cloud});
  CHECK(line({"test", "-g"}) == Commands{cloud});
  CHECK(line({"test", "cloud"}) == Commands{cloud});
  CHECK(line({"test", "-l"}) == Commands{here});
  CHECK(line({"test", "local"}) == Commands{here});
  // The user, 2026-12-06: "pra testar o owlview maestro test project
  // current": the remembered project, said in full.
  CHECK(line({"test", "project", "current"}) == Commands{cloud});
  CHECK(line({"test", "project", "current", "-l"}) == Commands{here});
  CHECK(line({"self", "test", "test", "project", "current"}) ==
        Commands{maestro::StepRun{
            .name = "self", .args = {"test", "test", "project", "current"}}});
  const RunTests some{.where = TestWhere::kLocal, .only = "playlist"};
  CHECK(line({"test", "-l", "-R", "playlist"}) == Commands{some});
  CHECK(line({"test", "-Rplaylist"}) == Commands{some});
  CHECK(line({"test", "--tests-regex=playlist"}) == Commands{some});
  // "build test" is the build, then the tests: what -T (test-after) does.
  CHECK(line({"B", "-x", "test"}) == Commands{Build{{"-x"}}, cloud});
  CHECK(line({"max", "test", "tail"}) ==
        Commands{Build{{"max"}}, cloud, Simple{Word::kTail}});
  CHECK(line({"test", "-l", "B", "-x"}) == Commands{here, Build{{"-x"}}});
  // A value waiting for it takes the word, as any other.
  CHECK(line({"-xo", "test"}) == Commands{Build{{"-xo", "test"}}});
  // -T and test-after stay the build's own.
  CHECK(line({"-xT"}) == Commands{Build{{"-xT"}}});
  CHECK(line({"max", "test-after"}) == Commands{Build{{"max", "test-after"}}});
}

TEST_CASE("step: one step for the run's worker, its arguments its own",
          "[commands]") {
  using Commands = std::vector<Command>;
  using maestro::StepRun;
  CHECK(line({"step", "vcpkg", "android"}) ==
        Commands{StepRun{.name = "vcpkg", .args = {"android"}}});
  // Everything after the name is the step's, a command word too.
  CHECK(line({"B", "-x", "step", "vcpkg", "-x", "test"}) ==
        Commands{Build{{"-x"}},
                 StepRun{.name = "vcpkg", .args = {"-x", "test"}}});
  CHECK(line_error({"step"}).starts_with("step: which one?"));
}

TEST_CASE("pair: the step pair, with the code and maybe the port",
          "[commands]") {
  using Commands = std::vector<Command>;
  using maestro::StepRun;
  CHECK(line({"pair", "123456"}) ==
        Commands{StepRun{.name = "pair", .args = {"123456"}}});
  CHECK(line({"pair", "123456", "41000"}) ==
        Commands{StepRun{.name = "pair", .args = {"123456", "41000"}}});
  CHECK(line_error({"pair"}).starts_with("pair: maestro pair <code>"));
  CHECK(line_error({"pair", "1", "2", "3"}).starts_with("pair: maestro pair"));
}

TEST_CASE("self: the step self, the words after it for the new binary",
          "[commands]") {
  using Commands = std::vector<Command>;
  using maestro::StepRun;
  CHECK(line({"self"}) == Commands{StepRun{.name = "self", .args = {}}});
  CHECK(line({"self", "B", "-x"}) ==
        Commands{StepRun{.name = "self", .args = {"B", "-x"}}});
}

TEST_CASE("libs: the libraries' names up to the next command", "[commands]") {
  using Commands = std::vector<Command>;
  using maestro::Libs;
  CHECK(line({"libs"}) == Commands{Libs{}});
  CHECK(line({"libs", "owl-stl", "B", "-x"}) ==
        Commands{Libs{.names = {"owl-stl"}}, maestro::Build{.args = {"-x"}}});
  CHECK(line_error({"libs", "-x"}).starts_with("-x is not libs'"));
}

TEST_CASE("shaders: its paths and -c up to the next command", "[commands]") {
  using Commands = std::vector<Command>;
  using maestro::Shaders;
  CHECK(line({"shaders"}) == Commands{Shaders{}});
  CHECK(line({"shaders", "-c", "src/fx", "blur.comp.glsl", "B", "-x"}) ==
        Commands{Shaders{.paths = {"src/fx", "blur.comp.glsl"}, .again = true},
                 maestro::Build{.args = {"-x"}}});
  // The folder most projects have: a path here, not the command again.
  CHECK(line({"shaders", "shaders"}) ==
        Commands{Shaders{.paths = {"shaders"}}});
  CHECK(line_error({"shaders", "-x"}).starts_with("-x is not shaders'"));
}

TEST_CASE("sounds: its paths and -c, as shaders", "[commands]") {
  using Commands = std::vector<Command>;
  using maestro::Sounds;
  CHECK(line({"sounds"}) == Commands{Sounds{}});
  CHECK(line({"sounds", "-c", "sounds", "click.mp3", "B", "-x"}) ==
        Commands{Sounds{.paths = {"sounds", "click.mp3"}, .again = true},
                 maestro::Build{.args = {"-x"}}});
  CHECK(line({"shaders", "sounds"}) == Commands{maestro::Shaders{}, Sounds{}});
  CHECK(line_error({"sounds", "-x"}).starts_with("-x is not sounds'"));
}

TEST_CASE("zips: the APK's two zips alone, with the build's letters",
          "[commands]") {
  using Commands = std::vector<Command>;
  using maestro::Zips;
  CHECK(line({"zips"}) == Commands{Zips{}});
  CHECK(line({"zips", "-D"}) == Commands{Zips{.args = {"-D"}}});
  // Another command after it, as after any other.
  CHECK(line({"zips", "-x", "B", "-x"}) ==
        Commands{Zips{.args = {"-x"}}, maestro::Build{.args = {"-x"}}});
}

TEST_CASE("doxy: open (alone too), close, and host with its folder",
          "[commands]") {
  using Commands = std::vector<Command>;
  using maestro::Doxy;
  using maestro::DoxyAction;
  CHECK(line({"doxy"}) == Commands{Doxy{}});
  CHECK(line({"doxy", "open"}) == Commands{Doxy{}});
  CHECK(line({"doxy", "close"}) ==
        Commands{Doxy{.action = DoxyAction::kClose, .html = {}}});
  CHECK(line({"doxy", "host", "/p/build/x/doc/html"}) ==
        Commands{
            Doxy{.action = DoxyAction::kHost, .html = "/p/build/x/doc/html"}});
  // Another command after it, as after any other.
  CHECK(line({"B", "-d", "doxy", "close", "tail"}) ==
        Commands{Build{{"-d"}}, Doxy{.action = DoxyAction::kClose, .html = {}},
                 Simple{Word::kTail}});
  CHECK(line_error({"doxy", "show"}).starts_with("show is not doxy's"));
  CHECK(line_error({"doxy", "host"}) == "doxy host: which folder?");
}

TEST_CASE("a command's letters are its own: others are refused", "[commands]") {
  CHECK(line_error({"change"}).starts_with("change what?"));
  CHECK(line_error({"change", "proj", "-x"})
            .starts_with("-x is not change proj's"));
  CHECK(line_error({"change", "proj", "-C"}).starts_with("no folder"));
  CHECK(line_error({"again", "-x"}).starts_with("-x is not again's"));
  // After another command, a build starts with its word.
  CHECK(line_error({"again", "-L", "max"})
            .starts_with("max: after another command"));
  // The words take nothing.
  CHECK(line_error({"tail", "-x"}).starts_with("tail takes nothing"));
  CHECK(line_error({"usage", "x"}).starts_with("usage takes nothing"));
  // help takes only its topics, and names them.
  CHECK(line_error({"help", "x"}) ==
        "x is not a topic of help: maestro help [adb]");
  CHECK(line_error({"help", "adb", "x"}).starts_with("help takes nothing"));
  CHECK(line_error({"tail", "adb"}).starts_with("tail takes nothing"));
  CHECK(line_error({"test", "-x"}).starts_with("-x is not test's"));
  CHECK(line_error({"test", "-g", "-l"}).starts_with("test: -g (cloud) or -l"));
  CHECK(line_error({"test", "-g", "-R", "x"})
            .starts_with("test: -R runs some tests here"));
  CHECK(line_error({"test", "-R"}).starts_with("-R needs a regex"));
  CHECK(line_error({"test", "project"}).starts_with("project needs current"));
  CHECK(line_error({"test", "project", "OwlView"})
            .starts_with("test: project OwlView: only current"));
}

TEST_CASE("a program in the foreground: its exit code", "[process]") {
  using Args = std::vector<std::string>;
  CHECK(run_foreground(Args{"true"}) == 0);
  CHECK(run_foreground(Args{"sh", "-c", "exit 3"}) == 3);
  CHECK(run_foreground(Args{"sh", "-c", "kill -TERM $$"}) == 128 + 15);
  CHECK_FALSE(run_foreground(Args{"maestro-no-such-program"}).has_value());
  CHECK_FALSE(run_foreground(Args{}).has_value());
}

TEST_CASE("a program's lines, one at a time, and its exit code", "[process]") {
  using Args = std::vector<std::string>;
  std::vector<std::string> lines;
  const auto keep = [&lines](std::string_view line) {
    lines.emplace_back(line);
  };
  // The last line without its newline comes too.
  CHECK(run_lines(Args{"sh", "-c", "printf 'a\\nbb\\n\\nc'; exit 3"}, keep) ==
        3);
  CHECK(lines == std::vector<std::string>{"a\n", "bb\n", "\n", "c"});
  lines.clear();
  // A line longer than one read is still one line.
  CHECK(run_lines(Args{"sh", "-c", "head -c 10000 /dev/zero | tr '\\0' x"},
                  keep) == 0);
  REQUIRE(lines.size() == 1);
  CHECK(lines.front() == std::string(10000, 'x'));
  CHECK_FALSE(run_lines(Args{"maestro-no-such-program"}, keep).has_value());
}

TEST_CASE("Termux's PREFIX, filled in where the shell lacks it", "[host]") {
  // The Fedora container's shell, where `maestro` runs without `native`:
  // Termux's CMake 4.5.2 reads $PREFIX/include/android/api-level.h.
  using Variables = std::vector<std::pair<std::string, std::string>>;
  CHECK(Host::missing_environment(true, "") ==
        Variables{{"PREFIX", std::string(Host::kTermuxPrefix)}});
  // Termux's own shell already has it, and a PC has no Termux.
  CHECK(Host::missing_environment(true, Host::kTermuxPrefix).empty());
  CHECK(Host::missing_environment(false, "").empty());
}
