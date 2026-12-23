// SPDX-License-Identifier: BSD-3-Clause

#include "session.h"

#include <PCH.h>

#include "boost.h"
#include "buildcleanup.h"
#include "buildlayout.h"
#include "buildview.h"
#include "buildwindow.h"
#include "cloudstep.h"
#include "cmakestep.h"
#include "codeindexstep.h"
#include "devicesteps.h"
#include "doxyhost.h"
#include "freememory.h"
#include "front.h"
#include "gradlestep.h"
#include "jobs.h"
#include "kotlindaemons.h"
#include "linecolor.h"
#include "lintstep.h"
#include "logcopy.h"
#include "mcp.h"
#include "menu_model.h"
#include "npmbuild.h"
#include "onlineclock.h"
#include "options.h"
#include "packages.h"
#include "phone.h"
#include "presets.h"
#include "process.h"
#include "project.h"
#include "readyapk.h"
#include "runlog.h"
#include "runs.h"
#include "selfbuild.h"
#include "selfwindow.h"
#include "settings.h"
#include "shaderbuild.h"
#include "signstep.h"
#include "soundbuild.h"
#include "target.h"
#include "testrun.h"
#include "vcpkgstep.h"
#include "worker.h"

namespace maestro {

namespace fs = std::filesystem;

namespace {

// Where maestro runs, for the phone's commands.
PhoneAccess phone_access(bool on_pc) {
#ifdef __ANDROID__
  return {on_pc, false};  // Termux itself.
#else
  return {on_pc, !on_pc};  // The container, around Termux.
#endif
}

// The preset `maestro self` builds: the one this binary came from, so the
// new binary takes its place; with proot-fedora, the proot's (from Termux,
// through proot-distro; in the container, there already).
SelfPreset self_preset(bool proot) {
#ifdef __ANDROID__
  return proot ? SelfBuild::kProotFedora
               : SelfBuild::kTermux;  // Termux's maestro, natively.
#else
  static_cast<void>(proot);
  return SelfBuild::kFedora;  // The proot's, in the container.
#endif
}

// The steps boost [--browsers-on], unboost and unfreeze (Boost), in the
// project at root. Without adb or Shizuku there is no boost, and the build
// goes on: never a failure.
// -M: the background apps closed (FreeMemory) through the phone's shell. False
// (no adb nor Shizuku) stops the build.
bool free_memory_step(Runner& runner, bool on_pc, const fs::path& root,
                      bool browsers_on) {
  const PhoneAccess access = phone_access(on_pc);
  Alerts alerts(runner, access, std::cout);
  Adb adb(runner, access, alerts, std::cout, {});
  const std::optional<PhoneShell> shell = phone_shell(runner, adb, alerts);
  if (!shell) {
    std::cout << "\nmaestro: no adb or Shizuku to close the background apps "
                 "with (build without -M, or turn one on)\n";
    alerts.no_access("Não deu para liberar a memória.");
    return false;
  }
  std::vector<std::string> own;
  if (auto packages = read_packages(root)) own.push_back(packages->app);
  FreeMemory(
      *shell, std::move(own), [] { return available_mb(); },
      [&runner](int seconds) { runner.sleep(seconds); })
      .run(browsers_on, std::cout);
  return true;
}

int boost_step(Runner& runner, bool on_pc, const fs::path& root,
               std::string_view name, bool browsers_on) {
  const PhoneAccess access = phone_access(on_pc);
  Alerts alerts(runner, access, std::cout);
  Adb adb(runner, access, alerts, std::cout, {});
  const std::optional<PhoneShell> shell = phone_shell(runner, adb, alerts);
  if (!shell) {
    if (name == "boost") {
      std::cout << "\n(no adb or Shizuku: building without the boost)\n";
      alerts.no_access("Compilando sem congelar os outros apps.");
    }
    std::cout.flush();
    return 0;
  }
  // The project's app, a prefix that keeps its debuggable ones too; none
  // in a project with no app to read.
  std::vector<std::string> own;
  if (auto packages = read_packages(root)) own.push_back(packages->app);
  Boost boost(
      *shell, root, std::move(own), [] { return available_mb(); },
      [] { return cpu_max_mhz(); },
      [&runner](int seconds) { runner.sleep(seconds); });
  if (name == "boost") {
    boost.boost(browsers_on, std::cout);
  } else if (name == "unboost") {
    boost.unboost(std::cout);
  } else {
    boost.restore_leftover(std::cout);
  }
  std::cout.flush();
  return 0;
}

}  // namespace

Session::Session(Host host, Ui& ui, Runner& runner)
    : host_(std::move(host)), ui_(ui), runner_(runner), libraries_() {
  std::error_code error;
  start_ = fs::current_path(error);
}

int Session::run_line(std::vector<std::string> args) {
  if (args.empty()) {
    // A build left in the background: its window again, not a second menu.
    if (const std::optional<int> code = reopen_running()) {
      if (next_) return run_next();
      return *code;
    }
    auto chosen = from_menu();
    if (!chosen) return fail(chosen.error());
    if (!*chosen) return kInterrupted;
    // Build with nothing set: the plain build (an empty line runs nothing).
    if ((*chosen)->empty()) return run(Build{});
    // A button's word (tail, stop, usage) or the build's options.
    args = std::move(**chosen);
  }
  auto line = parse_line(args);
  if (!line) return fail(line.error());
  for (const Command& command : *line) {
    const int code = run(command);
    // Chosen in the build's window after the run, even one that failed
    // (Retry).
    if (next_) return run_next();
    if (code != 0) return code;
  }
  return 0;
}

int Session::run_next() {
  std::vector<std::string> words = *std::exchange(next_, std::nullopt);
  // Build with nothing set: the plain build, as from the menu.
  if (words.empty()) return run(Build{});
  return run_line(std::move(words));
}

int Session::run(const Command& command) {
  return std::visit([this](const auto& it) { return run_one(it); }, command);
}

std::expected<std::optional<std::vector<std::string>>, std::string>
Session::from_menu() {
  auto project = enter_project();
  if (!project) return std::unexpected(project.error());
  auto settings = load_settings(kSettingsFile);
  if (!settings) {
    std::println(stderr, "maestro: {} (the menu starts empty)",
                 settings.error());
    settings = Settings{};
  }
  if (!ui_.interactive()) {
    return std::unexpected(
        "no terminal for the menu: give maestro a command (maestro usage)");
  }
  auto start = parse_args(settings->args);
  MenuModel model(for_next_build(start ? *start : Options{}), host_.on_pc());
  model.set_libraries(&libraries_);
  // The menu on the Ui's input thread; meanwhile, what needs no answer.
  std::future<std::optional<MenuAction>> answer = ui_.menu(model);
  stop_idle_kotlin();
  const std::optional<MenuAction> action = answer.get();
  if (!action) return std::nullopt;
  return model.args_for(*action);
}

int Session::run_one(const ChangeProject& command) {
  const fs::path file = host_.config_path();
  auto config = load_config(file);
  if (!config) return fail(config.error());
  if (!command.folder) {
    if (config->project.empty()) {
      std::println("no project yet: maestro change proj -C <folder>");
    } else {
      std::println("{}", config->project);
    }
    return 0;
  }
  auto project = resolve_project(*command.folder, start_, host_.home(),
                                 fs::path(config->project));
  if (!project) return fail(project.error());
  config->project = project->string();
  if (auto saved = save_config(file, *config)) return fail(*saved);
  std::println("maestro: the project is {}", config->project);
  return 0;
}

int Session::run_one(const RepeatBuild& command) {
  if (command.which == Repeat::kLast) {
    const fs::path file = host_.config_path();
    auto config = load_config(file);
    if (!config) return fail(config.error());
    if (config->last.project.empty()) {
      return fail("no build yet to repeat (maestro again -L)");
    }
    // The last build's project is the one it builds from now on.
    if (config->project != config->last.project) {
      config->project = config->last.project;
      if (auto saved = save_config(file, *config)) return fail(*saved);
      std::println("maestro: the project is {} again", config->project);
    }
    return build(config->last.args, /*repeated=*/true);
  }
  auto project = enter_project();
  if (!project) return fail(project.error());
  auto settings = load_settings(kSettingsFile);
  if (!settings) return fail(settings.error());
  if (settings->args.empty() && !fs::exists(kSettingsFile)) {
    return fail(std::format("no build yet in {} to repeat (maestro again -C)",
                            project->string()));
  }
  return build(settings->args, /*repeated=*/true);
}

int Session::run_one(const Build& command) {
  return build(command.args, /*repeated=*/false);
}

int Session::run_one(const RunTests& command) {
  auto project = enter_project();
  if (!project) return fail(project.error());
  return TestRun(runner_, ui_, host_.termux()).run(command);
}

int Session::run_one(const Simple& command) {
  switch (command.word) {
    case Word::kHelp:
      std::print("{}", help_text());
      return 0;
    case Word::kHelpAdb:
      std::print("{}", adb_help_text());
      return 0;
    case Word::kUsage:
      std::print("{}", usage_text());
      return 0;
    case Word::kTail:
    case Word::kStop:
    case Word::kUnfreeze:
      break;
    case Word::kMcp:
      return mcp();
    case Word::kClock:
      return clock();
    case Word::kWindow:
      return window();
  }
  auto project = enter_project();
  if (!project) return fail(project.error());
  if (command.word == Word::kTail) return tail();
  if (command.word == Word::kStop) return stop();
  // unfreeze: a boost a dead run left behind, undone (Boost).
  return boost_step(runner_, host_.on_pc(), *project, "unfreeze", false);
}

int Session::run_one(const StepRun& command) {
  constexpr std::string_view kUsage =
      "maestro step vcpkg <preset> | target <preset> [--clean] [--jobs N] "
      "[--verbose] | gradle-stop <preset> | sign <preset> | install <preset> "
      "[--port P] [--no-prompt] [--open] [--log] [--connect-only | "
      "--log-only] | boost [--browsers-on] | unboost | unfreeze | battery "
      "[--force] | free-memory [--browsers-on] | x11 <preset> [--preview] | "
      "sounds | lint <preset> [--check] [--qml] [--ast] [--ir] [--asm] [--doc] "
      "[--only TEXT]... [--only-checks] [--jobs N] | pyright | cloud "
      "<preset>:<variant>...";
  if (command.name == "worker") return worker(command.args);
  if (command.name == "self") return self(command.args);
  if (command.name == "pair") {
    // The phone's, no project's: `maestro pair <code> [port]`.
    const PhoneAccess access = phone_access(host_.on_pc());
    Alerts alerts(runner_, access, std::cout);
    Adb adb(runner_, access, alerts, std::cout, {}, scan_phone_ports,
            host_.config_path());
    const bool ok =
        adb.pair(command.args.at(0),
                 command.args.size() > 1 ? command.args.at(1) : std::string());
    std::cout.flush();
    return ok ? 0 : 1;
  }
  auto project = enter_project();
  if (!project) return fail(project.error());
  if (command.name == "cloud") {
    // Each target as <preset>:<variant>: termux is a preset here and there.
    std::vector<Target> targets;
    for (const std::string& arg : command.args) {
      const auto colon = arg.find(':');
      const std::optional<Target> target =
          colon == std::string::npos
              ? std::nullopt
              : cloud_target(arg.substr(0, colon), arg.substr(colon + 1));
      if (!target) {
        return fail(std::format("no cloud build {}: {}", arg, kUsage));
      }
      targets.push_back(*target);
    }
    if (targets.empty()) return fail(std::format("no target: {}", kUsage));
    const bool ok = CloudStep(runner_, *project, std::cout).build(targets);
    std::cout.flush();
    return ok ? 0 : 1;
  }
  if (command.name == "pyright") {
    const bool ok = LintStep::pyright(runner_, *project, std::cout);
    std::cout.flush();
    return ok ? 0 : 1;
  }
  if (command.name == "sounds") {
    // Every build asks; a project without any hears nothing of it.
    if (SoundBuild::sources(*project).empty()) return 0;
    return SoundBuild(runner_, phone_access(host_.on_pc()), std::cout)
        .run({*project}, false);
  }
  if (command.name == "battery" || command.name == "free-memory") {
    const std::string_view flag =
        command.name == "battery" ? "--force" : "--browsers-on";
    const bool on = command.args == std::vector<std::string>{std::string(flag)};
    if (!command.args.empty() && !on) {
      return fail(std::format("{}: {}", command.args.front(), kUsage));
    }
    const bool on_pc = host_.on_pc();
    const bool ok =
        command.name == "battery"
            ? Battery(runner_, phone_access(on_pc), std::cout).check(on)
            : free_memory_step(runner_, on_pc, *project, on);
    std::cout.flush();
    return ok ? 0 : 1;
  }
  if (command.name == "boost" || command.name == "unboost" ||
      command.name == "unfreeze") {
    const bool browsers_on =
        command.args == std::vector<std::string>{"--browsers-on"};
    if (!command.args.empty() && !browsers_on) {
      return fail(std::format("{}: {}", command.args.front(), kUsage));
    }
    return boost_step(runner_, host_.on_pc(), *project, command.name,
                      browsers_on);
  }
  if (command.args.empty()) return fail(std::format("no preset: {}", kUsage));
  const std::string& preset = command.args.front();
  auto presets = Presets::read(*project);
  if (!presets) return fail(presets.error());
  const bool on_pc = host_.on_pc();
  const bool through_native = phone_access(on_pc).through_native;
  // Termux's ~/.gradle on the phone (seen from the container too).
  const fs::path gradle_home =
      (on_pc ? fs::path(host_.home()) : fs::path(Host::kTermuxHome)) /
      ".gradle";
  int code = 1;
  if (command.name == "vcpkg") {
    const int jobs =
        build_jobs(on_pc, available_mb(), std::thread::hardware_concurrency());
    code = VcpkgStep(runner_, *project, *presets, !on_pc, through_native)
               .run(preset, Presets::process_env, jobs, std::cout);
  } else if (command.name == "lint") {
    const std::optional<Target> target = target_named(preset);
    if (!target) {
      return fail(std::format("no build here with the preset {}", preset));
    }
    LintRequest request;
    for (std::size_t i = 1; i < command.args.size(); ++i) {
      const std::string& arg = command.args[i];
      const bool has_value = i + 1 < command.args.size();
      if (arg == "--check") {
        request.check = true;
      } else if (arg == "--qml") {
        request.qml = true;
      } else if (arg == "--ast" || arg == "--ir" || arg == "--asm") {
        request.outputs.push_back(arg.substr(2));
      } else if (arg == "--doc") {
        request.doc = true;
      } else if (arg == "--only-checks") {
        request.only_checks = true;
      } else if (arg == "--only" && has_value) {
        request.only.push_back(command.args[++i]);
      } else if (arg == "--jobs" && has_value) {
        int jobs = 0;
        const std::string& value = command.args[++i];
        const auto [end, parsed] =
            std::from_chars(value.data(), value.data() + value.size(), jobs);
        if (parsed != std::errc() || end != value.data() + value.size() ||
            jobs < 1) {
          return fail(std::format("--jobs {}: not a count", value));
        }
        request.jobs = jobs;
      } else {
        return fail(std::format("{} is not the step's: {}", arg, kUsage));
      }
    }
    code = LintStep(runner_, *project, target->build_dir,
                    fs::path(Host::kTermuxHome))
                   .run(request, std::cout)
               ? 0
               : 1;
  } else if (command.name == "x11") {
    const std::optional<Target> target = target_named(preset);
    if (!target || !target->is_termux()) {
      return fail(std::format("no Termux build with the preset {}", preset));
    }
    const bool preview =
        command.args.size() == 2 && command.args[1] == "--preview";
    if (command.args.size() > 1 && !preview) {
      return fail(std::format("{}: {}", command.args[1], kUsage));
    }
    code = TermuxX11(runner_, phone_access(on_pc), std::cout)
                   .open(target->build_dir, preview)
               ? 0
               : 1;
  } else if (command.name == "install") {
    const std::optional<Target> target = target_named(preset, /*cloud=*/true);
    if (!target || !target->makes_apk()) {
      return fail(std::format("no APK with the preset {}", preset));
    }
    InstallRequest request;
    for (std::size_t i = 1; i < command.args.size(); ++i) {
      const std::string& arg = command.args[i];
      if (arg == "--no-prompt") {
        request.prompt = false;
      } else if (arg == "--open") {
        request.open = true;
      } else if (arg == "--log") {
        request.log = true;
      } else if (arg == "--connect-only") {
        request.connect_only = true;
      } else if (arg == "--log-only") {
        request.log_only = true;
      } else if (arg == "--port" && i + 1 < command.args.size()) {
        request.port = command.args[++i];
      } else {
        return fail(std::format("{} is not the step's: {}", arg, kUsage));
      }
    }
    auto packages = read_packages(*project);
    if (!packages) return fail(packages.error());
    const Variant variant = target->variant();
    // The port typed on this terminal, when there is one to ask on. A
    // native job (an agent's `native maestro B …`) has a tmux pane for
    // stdin that nobody types in, and its stdout goes through native-run's
    // `| tee`: no question there, it would wait forever.
    Adb::Ask ask;
    if (isatty(STDIN_FILENO) == 1 && isatty(STDOUT_FILENO) == 1) {
      ask = []() -> std::optional<std::string> {
        std::string line;
        if (!std::getline(std::cin, line)) return std::nullopt;
        return line;
      };
    }
    code = InstallStep(runner_, PhoneAccess{on_pc, through_native}, std::cout,
                       std::move(ask), scan_phone_ports, host_.config_path())
                   .run(target->signed_apk(), variant.package(*packages),
                        variant.activity(*packages), request)
               ? 0
               : 1;
  } else if (command.name == "sign") {
    // A cloud APK is signed here too.
    const std::optional<Target> target = target_named(preset, /*cloud=*/true);
    if (!target || !target->makes_apk()) {
      return fail(std::format("no APK with the preset {}", preset));
    }
    const std::string home =
        on_pc ? host_.home() : std::string(Host::kTermuxHome);
    code = SignStep(runner_, *project, *target, home, on_pc, through_native)
                   .run(std::cout)
               ? 0
               : 1;
  } else if (command.name == "target" || command.name == "gradle-stop") {
    const std::optional<Target> target = target_named(preset);
    if (!target) {
      return fail(std::format("no build here with the preset {}", preset));
    }
    if (command.name == "gradle-stop") {
      GradleStep(runner_, *project, target->build_dir, gradle_home)
          .stop(std::cout);
      code = 0;
    } else {
      BuildRequest request;
      for (std::size_t i = 1; i < command.args.size(); ++i) {
        const std::string& arg = command.args[i];
        if (arg == "--clean") {
          request.clean = true;
        } else if (arg == "--verbose") {
          request.verbose = true;
        } else if (arg == "--jobs" && i + 1 < command.args.size()) {
          int jobs = 0;
          const std::string& value = command.args[++i];
          const auto [end, parsed] =
              std::from_chars(value.data(), value.data() + value.size(), jobs);
          if (parsed != std::errc() || end != value.data() + value.size() ||
              jobs < 1) {
            return fail(std::format("--jobs {}: not a count", value));
          }
          request.jobs = jobs;
        } else {
          return fail(std::format("{} is not the step's: {}", arg, kUsage));
        }
      }
      code = CMakeStep(runner_, *project, *presets, *target, on_pc,
                       through_native, gradle_home)
                 .run(request, std::cout);
    }
  } else {
    return fail(std::format("no step {} in C++: {}", command.name, kUsage));
  }
  std::cout.flush();
  return code;
}

int Session::build(const std::vector<std::string>& args, bool repeated) {
  auto parsed = parse_args(args);
  if (!parsed) return fail(parsed.error());
  Options& options = *parsed;
  if (repeated) options = for_next_build(options);
  auto project = enter_project();
  if (!project) return fail(project.error());
  // A TypeScript project (the userscript's): its npm scripts, not an APK.
  if (project_kind(*project) == ProjectKind::kNpm) {
    record(*project, compose_args(for_next_build(options)));
    return build_npm(options, *project);
  }
  if (project_kind(*project) == ProjectKind::kLibrary) {
    record(*project, compose_args(for_next_build(options)));
    return build_library(options, *project);
  }
  if (auto error = check(options, host_.on_pc())) return fail(*error);
  const std::vector<std::string> words = compose_args(options);
  if (repeated) {
    std::println("maestro: again: maestro {}",
                 words.empty() ? "build" : shell_join(words));
  }
  record(*project, compose_args(for_next_build(options)));
  move_build_dirs(*project);
  // Just before the steps, on the file clock: what they sign is newer.
  const fs::file_time_type started = fs::file_time_type::clock::now();
  const int code = front(options);
  if (code == 0 && !options.has("background")) {
    after_build(*project, options, started);
  }
  // -d's Doxygen HTML served and opened in Firefox once the build went well
  // (the user, 2026-12-09: "depois faz o maestro chamar o doxygen
  // automaticamente no build doc"), after the worker's unboost: the boost
  // freezes Firefox. A host already up serves it as it is now.
  if (code == 0 && options.has("doc") && !options.has("background")) {
    static_cast<void>(DoxyHost(runner_, phone_access(host_.on_pc()), *project,
                               self_path(), std::cout)
                          .open());
  }
  // The code index after a build that went well (CodeIndexStep): a line
  // that says what it did, never the build's exit code. -k builds nothing.
  if (code == 0 && !options.has("check-only")) {
    ui_.say(CodeIndexStep(runner_, *project, host_.on_pc())
                .run(target_for(options, host_.on_pc())));
  }
  // -T (test-after, the word test-after or test in a build): maestro test
  // after a build that went well, as `maestro B ... test` runs it.
  if (code != 0 || !options.has("test-after")) return code;
  return TestRun(runner_, ui_, host_.termux()).run(RunTests{});
}

int Session::run_one(const Zips& command) {
  auto project = enter_project();
  if (!project) return fail(project.error());
  auto parsed = parse_args(command.args);
  if (!parsed) return fail(parsed.error());
  if (parsed->has("cloud")) {
    return fail("zips: here only; the cloud's APK makes its zips itself (-g)");
  }
  auto presets = Presets::read(*project);
  if (!presets) return fail(presets.error());
  const bool on_pc = host_.on_pc();
  const bool through_native = phone_access(on_pc).through_native;
  const fs::path gradle_home =
      (on_pc ? fs::path(host_.home()) : fs::path(Host::kTermuxHome)) /
      ".gradle";
  // Each build dir the letters pick (-A: the three), as a build's.
  for (const Target& target : targets_for(*parsed, on_pc)) {
    if (!target.makes_apk()) {
      return fail(std::format("zips: {} makes no APK", target.preset));
    }
    const bool ok = CMakeStep(runner_, *project, *presets, target, on_pc,
                              through_native, gradle_home)
                        .zips(std::cout);
    std::cout.flush();
    if (!ok) return 1;
  }
  return 0;
}

int Session::run_one(const Libs& command) {
  auto config = load_config(host_.config_path());
  if (!config) return fail(config.error());
  // As the Projects tab: the folder of the project maestro builds.
  const fs::path folder = config->project.empty()
                              ? fs::path(host_.home()) / "projects"
                              : fs::path(config->project).parent_path();
  const auto chosen = LibraryBuild::choose(folder, command.names);
  if (!chosen) return fail(chosen.error());
  if (chosen->empty()) {
    std::println("libs: nothing outdated in {}", folder.string());
    return 0;
  }
  std::ofstream log;
  if (command.log) log.open(*command.log, std::ios::app);
  std::ostream& out = command.log ? log : std::cout;
  return LibraryBuild(runner_, phone_access(host_.on_pc()), out).run(*chosen);
}

std::expected<std::vector<fs::path>, std::string> Session::source_paths(
    const std::vector<std::string>& typed) {
  std::vector<fs::path> paths;
  for (const std::string& path : typed) {
    paths.push_back((start_ / path).lexically_normal());
  }
  if (paths.empty()) {
    auto project = enter_project();
    if (!project) return std::unexpected(project.error());
    paths.push_back(*project);
  }
  return paths;
}

int Session::run_one(const Shaders& command) {
  const auto paths = source_paths(command.paths);
  if (!paths) return fail(paths.error());
  return ShaderBuild(runner_, phone_access(host_.on_pc()), std::cout)
      .run(*paths, command.again);
}

int Session::run_one(const Sounds& command) {
  const auto paths = source_paths(command.paths);
  if (!paths) return fail(paths.error());
  return SoundBuild(runner_, phone_access(host_.on_pc()), std::cout)
      .run(*paths, command.again);
}

int Session::run_one(const Doxy& command) {
  // The host itself needs no project: what it serves is its argument.
  if (command.action == DoxyAction::kHost) {
    return DoxyHost::serve(command.html.value_or(""), DoxyHost::kPort);
  }
  auto project = enter_project();
  if (!project) return fail(project.error());
  DoxyHost host(runner_, phone_access(host_.on_pc()), *project, self_path(),
                std::cout);
  // What open and close call (rule 11: a table of members).
  struct DoxyRun {
    DoxyAction action;
    bool (DoxyHost::*run)();
  };
  static constexpr auto kDoxyRuns = std::to_array<DoxyRun>({
      {.action = DoxyAction::kOpen, .run = &DoxyHost::open},
      {.action = DoxyAction::kClose, .run = &DoxyHost::close},
  });
  const auto found =
      std::ranges::find(kDoxyRuns, command.action, &DoxyRun::action);
  const bool ok = found != kDoxyRuns.end() && (host.*found->run)();
  std::cout.flush();
  return ok ? 0 : 1;
}

void Session::move_build_dirs(const fs::path& project) const {
  try {
    for (const std::string& moved : BuildLayout(project).migrate(std::cout)) {
      std::println("build layout: {}", moved);
    }
  } catch (const fs::filesystem_error& error) {
    // The steps still run: CMake makes each build dir anew where its
    // preset says.
    std::println(stderr, "maestro: build layout: {}", error.what());
  }
}

void Session::after_build(const fs::path& project, const Options& options,
                          fs::file_time_type started) const {
  if (options.has("check-only")) return;
  const std::vector<Target> targets = targets_for(options, host_.on_pc());
  // What these say also goes to the run's log, after the steps' lines.
  std::ostringstream said;
  // ready-apk/: each APK signed by this run (SignStep, in the worker).
  auto packages = read_packages(project);
  for (const Target& target : targets) {
    if (target.is_termux()) continue;
    std::error_code error;
    const fs::path signed_apk = project / target.signed_apk();
    if (!fs::is_regular_file(signed_apk, error) ||
        fs::last_write_time(signed_apk, error) < started || error) {
      continue;
    }
    if (!packages) {
      said << std::format("ready-apk: {}\n", packages.error());
      break;
    }
    auto copy = ReadyApk(target, project, *packages).keep();
    said << (copy ? std::format("ready: {}\n",
                                fs::relative(*copy, project).string())
                  : copy.error() + "\n");
  }
  // The leftovers: only what a build here leaves (worker.py's clean_up()).
  if (!options.has("cloud")) {
    std::set<fs::path> roots;
    auto presets = Presets::read(project);
    if (!presets) {
      said << std::format("cleanup: {}\n", presets.error());
    } else {
      for (const Target& target : targets) {
        auto root = presets->vcpkg_root(target.preset, Presets::process_env);
        if (root && *root) roots.insert(**root);
      }
    }
    // Termux's ~/.gradle on the phone (seen from the container too).
    const fs::path home =
        host_.on_pc() ? fs::path(host_.home()) : fs::path(Host::kTermuxHome);
    said << "\n==> cleanup\n";
    const auto begun = std::chrono::steady_clock::now();
    BuildCleanup({roots.begin(), roots.end()}, home / ".gradle").run(said);
    const std::chrono::duration<double> took =
        std::chrono::steady_clock::now() - begun;
    said << std::format("==> cleanup: {:.1f} s\n", took.count());
  }
  const std::string text = said.str();
  if (text.empty()) return;
  std::print("{}", text);
  const std::optional<std::string> named = options.value("log-file");
  const std::optional<fs::path> log =
      named ? std::optional<fs::path>(*named) : Runs().newest_log();
  if (log) std::ofstream(*log, std::ios::app) << text;
}

int Session::clock() {
  // The user, 2026-12-09: "ajusta o relogio online ja que o proot e termux
  // erram". The answer, from cpp-httplib in this process: the same on any
  // system, gh or not; the median of the sites that answered.
  const std::optional<std::string> bundle = OnlineClock::ca_bundle();
  const std::optional<OnlineClock::Reading> reading = OnlineClock().measure();
  const std::time_t now = std::time(nullptr);
  const std::string system = RunLog::clock(now);
  if (reading) RunLog::set_clock_offset(reading->offset);
  std::println("the system's hour: {}", system);
  std::println("maestro's hour:    {} (clock {})", RunLog::clock(now),
               OnlineClock::describe(reading));
  std::println("CA bundle:         {}",
               bundle.value_or("none found (the system's store)"));
  return reading ? 0 : 1;
}

int Session::tail() {
  const std::optional<fs::path> log = Runs().newest_log();
  if (!log) return fail(std::format("no run log in {}/ yet", Runs::kLogs));
  std::println("\n==> {}; Ctrl+C to stop", log->string());
  // Out before tail's lines, which go straight to the terminal.
  std::fflush(stdout);
  const std::vector<std::string> follow = {"tail", "-n", "+1", "-F",
                                           log->string()};
  std::expected<int, std::string> code;
  // tail owns the terminal until Ctrl+C: no spinner over its lines.
  ui_.hand_over();
  if (LineColor::wanted()) {
    // On a terminal, each line in the build's view (src/ui/buildview.h), the
    // floor under them. Without a tick between tail's lines, the spinner
    // and a new width wait for the next line.
    BuildView view;
    code = run_lines(follow, [&view](std::string_view line) {
      view.line(std::cout, line);
      std::cout.flush();
    });
    // The last message stays as it is, `…` for its spinner.
    view.leave(std::cout);
  } else {
    code = run_foreground(follow);
  }
  ui_.take_back();
  if (!code) return fail(code.error());
  if (*code == kInterrupted) {
    std::println("");
    return 0;
  }
  return *code;
}

int Session::mcp() {
  // The protocol keeps the real stdout; maestro's own lines (a project
  // remembered the first time) go to stderr from now on, out of its way.
  const int protocol = ::dup(STDOUT_FILENO);
  if (protocol < 0 || ::dup2(STDERR_FILENO, STDOUT_FILENO) < 0) {
    return fail(std::format("mcp: no stdout: {}", std::strerror(errno)));
  }
  McpServer server(runner_, self_path(), [this] { return enter_project(); });
  return server.serve(std::cin, [protocol](std::string_view text) {
    while (!text.empty()) {
      const ssize_t wrote = ::write(protocol, text.data(), text.size());
      if (wrote < 0 && errno == EINTR) continue;
      if (wrote <= 0) return;
      text.remove_prefix(static_cast<std::size_t>(wrote));
    }
  });
}

int Session::stop() {
  const std::optional<fs::path> log = Runs().stop_newest();
  if (!log) {
    std::println(stderr, "maestro: no run going on");
    return 1;
  }
  std::println("stopping the run of {} (maestro tail shows its end)",
               log->string());
  return 0;
}

void Session::record(const fs::path& project,
                     const std::vector<std::string>& words) const {
  auto settings = load_settings(kSettingsFile);
  if (settings) {
    settings->args = words;
    if (auto saved = save_settings(kSettingsFile, *settings)) {
      std::println(stderr, "maestro: {}", *saved);
    }
  }
  const fs::path file = host_.config_path();
  auto config = load_config(file);
  if (!config) return;
  config->last = {.project = project.string(), .args = words};
  if (auto saved = save_config(file, *config)) {
    std::println(stderr, "maestro: {}", *saved);
  }
}

int Session::front(const Options& options) {
  const bool on_pc = host_.on_pc();
  std::vector<Target> targets = targets_for(options, on_pc);
  const std::string preset = targets.front().preset;
  Front front(runner_, options, std::move(targets), self_path(),
              phone_access(on_pc), on_pc ? "Linux" : "Termux");
  // Before, what an earlier build left; after, this one's, unless its worker
  // still builds (Ctrl+C twice leaves it running): its Gradle client keeps
  // them.
  stop_idle_kotlin();
  // The run owns the terminal while it is followed (its lines and Ctrl+C).
  ui_.hand_over();
  // On a terminal, the build's window (the user, 2026-12-09: "o que é mais
  // essencial que eu quero é que o build não trave o terminal inteiro");
  // elsewhere (an agent through `native`, a pipe, --background), the lines
  // as they come.
  const bool windowed =
      LineColor::wanted() && ui_.interactive() && !options.has("background");
  const int code =
      windowed ? in_window(front, options, preset) : front.launch(std::cout);
  std::cout.flush();
  ui_.take_back();
  stop_idle_kotlin();
  return code;
}

int Session::self(std::vector<std::string> args) {
  // `maestro self [test] [proot-fedora] [words…]`: rebuilt from its sources
  // (with test, the tests' own build and ctest first: the user, 2026-12-06,
  // "adiciona um maestro self test que compila com os testes"), then the
  // new binary in this process's place, given the words after them (the
  // menu with none, on a terminal; an agent's run without words just ends).
  if (host_.on_pc()) {
    return fail(
        "maestro self builds on the phone (the termux preset, or the fedora "
        "one in its proot)");
  }
  const fs::path self = self_path();  // Before the install replaces it.
  // The words of self itself, in any order, before the new binary's: test
  // (the tests first), proot-fedora (the proot's maestro, from Termux; the
  // user, 2026-12-10: "Faz o um comando maestro self proot-fedora para
  // compilar um executavel aarch no proot") and --log (the window's child
  // writes the log the window follows).
  struct SelfWord {
    std::string_view name;
    // Takes the word (and its value) off args; false: a value is missing.
    bool (*take)(SelfChoice& choice, std::vector<std::string>& args);
  };
  static constexpr auto kSelfWords = std::to_array<SelfWord>({
      {"test",
       [](SelfChoice& choice, std::vector<std::string>& args) {
         choice.tests = true;
         args.erase(args.begin());
         return true;
       }},
      {"proot-fedora",
       [](SelfChoice& choice, std::vector<std::string>& args) {
         choice.proot = true;
         args.erase(args.begin());
         return true;
       }},
      {"--log",
       [](SelfChoice& choice, std::vector<std::string>& args) {
         if (args.size() < 2) return false;
         choice.log = args[1];
         args.erase(args.begin(), args.begin() + 2);
         return true;
       }},
  });
  SelfChoice choice;
  while (!args.empty()) {
    const auto* word =
        std::ranges::find(kSelfWords, args.front(), &SelfWord::name);
    if (word == kSelfWords.end()) break;
    if (!word->take(choice, args)) {
      return fail(std::format("maestro self {}: which file?", word->name));
    }
  }
  const SelfPreset preset = self_preset(choice.proot);
  // From Termux the proot's binary is another one: nothing moved aside,
  // nothing opened (glibc's, it runs in the container).
  const bool other_binary = preset == SelfBuild::kProotFedora;
  if (other_binary && !args.empty()) {
    return fail(std::format(
        "maestro self proot-fedora builds the proot's maestro, which Termux "
        "doesn't open: no words after it ({})",
        args.front()));
  }
  SelfBuild build(runner_, phone_access(false), preset,
                  choice.tests ? SelfTests::kFirst : SelfTests::kSkip,
                  maestro_source(), other_binary ? fs::path() : self,
                  std::cout);
  const fs::path log = choice.log.value_or(build.log_path(std::time(nullptr)));
  // On a terminal, the build's window, as a build's (not the window's own
  // child, which has --log).
  if (!choice.log && LineColor::wanted() && ui_.interactive()) {
    return self_in_window(choice, other_binary, self, log, std::move(args));
  }
  std::cout << std::format("maestro self: {} (log {})\n",
                           maestro_source().string(), log.string());
  if (const int code = build.run(log); code != 0) return code;
  if (other_binary) {
    std::cout << "The proot's new maestro is in its ~/.local/bin (run it in "
                 "the container: maestro).\n";
    return 0;
  }
  const bool terminal = isatty(STDIN_FILENO) == 1 && isatty(STDOUT_FILENO) == 1;
  if (args.empty() && !terminal) {
    std::cout << std::format("The new maestro is in place: {}\n",
                             self.string());
    return 0;
  }
  return open_new(self, std::move(args));
}

int Session::self_in_window(const SelfChoice& choice, bool other_binary,
                            const fs::path& self, const fs::path& log,
                            std::vector<std::string> args) {
  std::vector<std::string> words;
  if (choice.tests) words.emplace_back("test");
  if (choice.proot) words.emplace_back("proot-fedora");
  SelfRun run(runner_, self, words);
  const std::expected<Front::Started, std::string> started = run.start(log);
  if (!started) return fail(started.error());
  // The menu's settings, when there is a project to read them from.
  Options start;
  if (enter_project()) {
    if (auto settings = load_settings(kSettingsFile)) {
      if (auto parsed = parse_args(settings->args)) start = *parsed;
    }
  }
  MenuModel model(for_next_build(start), host_.on_pc());
  model.set_libraries(&libraries_);
  std::string title = "self";
  for (const std::string& word : words) title += " " + word;
  ui_.hand_over();
  std::optional<int> code;
  std::optional<MenuAction> action;
  {
    LogCopy copier(runner_, phone_access(host_.on_pc()), host_.downloads());
    BuildWindow window(run, model, copier, title);
    code = window.run(*started, std::cout);
    action = window.next();
  }
  std::cout.flush();
  ui_.take_back();
  std::optional<std::vector<std::string>> next;
  if (action) next = model.args_for(*action);
  // Build again here is this rebuild, not the project's last build.
  if (action == MenuAction::kAgain) {
    next = words;
    next->insert(next->begin(), "self");
  }
  // Left running (Background): `maestro tail` doesn't follow it, its log
  // does.
  if (!code) {
    std::cout << std::format("maestro self goes on: its log is {}\n",
                             log.string());
    return 0;
  }
  if (*code != 0 || other_binary) {
    next_ = std::move(next);
    return *code;
  }
  // The new maestro in this one's place, with the words given after self or
  // the menu's choice; the menu with neither.
  if (args.empty() && next) args = std::move(*next);
  return open_new(self, std::move(args));
}

int Session::build_npm(const Options& options, const fs::path& project) {
  if (auto refused = npm_refusal(options)) return fail(*refused);
  NpmBuild build(runner_, phone_access(host_.on_pc()), project, std::cout);
  const std::optional<std::string> given = options.value("log-file");
  const fs::path log =
      given ? fs::path(*given) : build.log_path(std::time(nullptr));
  // -L: the window's own child (or a caller that chose the log): the chain
  // here, its lines on the output and in the log.
  if (!given && options.has("background")) {
    auto started =
        runner_.start(SelfRun::build_of(runner_, self_path()).command(log));
    if (!started) return fail(started.error());
    std::cout << std::format("maestro: {}'s build goes on; its log is {}\n",
                             project.filename().string(), log.string());
    return 0;
  }
  if (!given && LineColor::wanted() && ui_.interactive()) {
    return npm_in_window(project, log);
  }
  std::cout << std::format("maestro B: {} (log {})\n", project.string(),
                           log.string());
  return build.run(log);
}

int Session::npm_in_window(const fs::path& project, const fs::path& log) {
  SelfRun run = SelfRun::build_of(runner_, self_path());
  const std::expected<Front::Started, std::string> started = run.start(log);
  if (!started) return fail(started.error());
  return follow_child(run, *started, "npm " + project.filename().string());
}

int Session::build_library(const Options& options, const fs::path& project) {
  if (auto refused = npm_refusal(options, "a library compiles it")) {
    return fail(*refused);
  }
  const std::string name = project.filename().string();
  const bool window = LineColor::wanted() && ui_.interactive();
  if (!window && !options.has("background")) {
    return run_one(Libs{.names = {name}, .log = options.value("log-file")});
  }
  // The window's log, from nothing: the library's own one starts over too.
  const fs::path log = options.value("log-file")
                           ? fs::path(*options.value("log-file"))
                           : project / "libs" / "maestro-window.log";
  std::error_code error;
  if (!options.value("log-file")) fs::remove(log, error);
  SelfRun run = SelfRun::libs_of(runner_, self_path(), name);
  const std::expected<Front::Started, std::string> started = run.start(log);
  if (!started) return fail(started.error());
  if (options.has("background")) {
    std::cout << std::format("maestro: {}'s build goes on; its log is {}\n",
                             name, log.string());
    return 0;
  }
  return follow_child(run, *started, name);
}

int Session::follow_child(WindowRun& run, const Front::Started& started,
                          const std::string& title) {
  MenuModel model(Options{}, host_.on_pc());
  model.set_libraries(&libraries_);
  ui_.hand_over();
  std::optional<int> code;
  std::optional<MenuAction> action;
  {
    LogCopy copier(runner_, phone_access(host_.on_pc()), host_.downloads());
    BuildWindow window(run, model, copier, title);
    code = window.run(started, std::cout);
    action = window.next();
  }
  std::cout.flush();
  ui_.take_back();
  if (action) next_ = model.args_for(*action);
  // Build again here is this one: `again` keeps the APK's builds only.
  if (action == MenuAction::kAgain) next_ = {"B"};
  // Left running (Background): its log is where it goes on.
  if (!code) {
    std::cout << std::format("{}'s build goes on: its log is {}\n", title,
                             started.log.string());
    return 0;
  }
  return *code;
}

int Session::open_new(const fs::path& self, std::vector<std::string> args) {
  std::cout << "Opening the new maestro.\n" << std::flush;
  std::vector<std::string> words = {self.string()};
  words.insert(words.end(), args.begin(), args.end());
  std::vector<char*> argv;
  for (std::string& word : words) argv.push_back(word.data());
  argv.push_back(nullptr);
  ::execv(self.c_str(), argv.data());
  return fail(std::format("can't open the new maestro {}: {}", self.string(),
                          std::strerror(errno)));
}

int Session::in_window(Front& front, const Options& options,
                       std::string preset) {
  const std::expected<Front::Started, int> started = front.start(std::cout);
  if (!started) return started.error();
  FrontRun run(front);
  return follow_in_window(front, run, options, std::move(preset), *started);
}

int Session::follow_in_window(Front& front, WindowRun& run,
                              const Options& options, std::string preset,
                              const Front::Started& started) {
  MenuModel model(for_next_build(options), host_.on_pc());
  model.set_libraries(&libraries_);
  // The menu's Docs: the project's Doxygen host (build() entered the
  // project: it is the current folder).
  std::error_code error;
  DoxyDocs docs(runner_, phone_access(host_.on_pc()), fs::current_path(error),
                self_path());
  LogCopy copier(runner_, phone_access(host_.on_pc()), host_.downloads());
  BuildWindow window(run, model, copier, std::move(preset), &docs);
  const std::optional<int> code = window.run(started, std::cout);
  if (const std::optional<MenuAction> action = window.next()) {
    next_ = model.args_for(*action);
  }
  return front.after(code, started, std::cout);
}

int Session::window() {
  if (const std::optional<int> code = reopen_running()) return *code;
  return fail("no build runs here, or this isn't a terminal: maestro tail");
}

std::optional<int> Session::reopen_running() {
  // The window needs a terminal; elsewhere (an agent, a pipe) the menu's own
  // refusal says what to do.
  if (!ui_.interactive() || !LineColor::wanted()) return std::nullopt;
  // Where the menu ran first: the Projects tab may have picked another
  // project since, and the build to go back to is still that one's.
  std::error_code error;
  std::expected<fs::path, std::string> project = fs::current_path(error);
  std::optional<Runs::Going> going = Runs().going();
  if (!going) {
    project = enter_project();
    if (!project) return std::nullopt;
    going = Runs().going();
  }
  if (!going) return std::nullopt;
  auto options = parse_args(going->words);
  if (!options) {
    std::println(stderr,
                 "maestro: can't read the running build's options ({}): "
                 "maestro tail follows it",
                 options.error());
    return std::nullopt;
  }
  const bool on_pc = host_.on_pc();
  std::vector<Target> targets = targets_for(*options, on_pc);
  std::string preset = targets.front().preset;
  Front front(runner_, *options, std::move(targets), self_path(),
              phone_access(on_pc), on_pc ? "Linux" : "Termux");
  AdoptedRun run(front, going->worker, going->log);
  ui_.hand_over();
  const int code = follow_in_window(
      front, run, *options, std::move(preset),
      Front::Started{.worker = going->worker, .log = going->log, .offset = 0});
  std::cout.flush();
  ui_.take_back();
  // What the front that left it in the background never did: ready-apk/ and
  // the cleanup, once the run went well.
  if (code == 0) after_build(*project, *options, going->started);
  return code;
}

int Session::worker(const std::vector<std::string>& args) {
  // The front's marks: --native-rerun (what Runs::is_worker() looks for)
  // and the log the front started.
  std::vector<std::string> words;
  std::optional<fs::path> log;
  for (std::size_t i = 0; i < args.size(); ++i) {
    if (args[i] == "--native-rerun") continue;
    if (args[i] == "--run-log" && i + 1 < args.size()) {
      log = args[++i];
      continue;
    }
    words.push_back(args[i]);
  }
  if (!log) return fail("maestro step worker: no --run-log <log>");
  auto parsed = parse_args(words);
  if (!parsed) return fail(parsed.error());
  if (auto error = check(*parsed, host_.on_pc())) return fail(*error);
  // `native` runs it in the front's folder, seen from Termux: the project,
  // for this run and the steps it runs (enter_project()).
  std::error_code error;
  const fs::path project = fs::current_path(error);
  if (error) return fail(std::format("no current folder: {}", error.message()));
  setenv("MAESTRO_PROJECT", project.c_str(), 1);
  return run_worker(runner_, *parsed, targets_for(*parsed, host_.on_pc()), *log,
                    host_.on_pc());
}

void Session::stop_idle_kotlin() const {
  const int stopped = KotlinDaemons().stop_idle(
      [](pid_t pid, int signal) { return ::kill(pid, signal); });
  if (stopped > 0) {
    ui_.say(std::format("kotlin: {} idle compile daemon(s) stopped", stopped));
  }
}

std::expected<fs::path, std::string> Session::enter_project() {
  const fs::path file = host_.config_path();
  auto config = load_config(file);
  if (!config) return std::unexpected(config.error());
  fs::path project;
  const char* only = std::getenv("MAESTRO_PROJECT");
  if (only != nullptr && *only != '\0') {
    auto found =
        resolve_project(only, start_, host_.home(), fs::path(config->project));
    if (!found) {
      return std::unexpected(std::format("MAESTRO_PROJECT: {}", found.error()));
    }
    project = *found;
  } else if (!config->project.empty()) {
    auto found = find_project(config->project);
    if (!found || *found != fs::path(config->project)) {
      return std::unexpected(
          std::format("the project {} is gone; maestro change proj -C "
                      "<folder> names another",
                      config->project));
    }
    project = *found;
  } else {
    auto found = find_project(start_);
    if (!found) {
      return std::unexpected(std::format(
          "{}; maestro change proj -C <folder> names one", found.error()));
    }
    project = *found;
    config->project = project.string();
    if (auto saved = save_config(file, *config)) {
      return std::unexpected(*saved);
    }
    std::println(
        "maestro: the project is {} from now on (maestro change proj -C "
        "<folder> changes it)",
        config->project);
  }
  std::error_code error;
  fs::current_path(project, error);
  if (error) {
    return std::unexpected(
        std::format("can't go to {}: {}", project.string(), error.message()));
  }
  return project;
}

}  // namespace maestro
