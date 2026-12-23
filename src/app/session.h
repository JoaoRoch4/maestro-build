// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_SESSION_H
#define MAESTRO_SESSION_H

#include <PCH.h>

#include "commands.h"
#include "front.h"
#include "host.h"
#include "librarybuild.h"
#include "options.h"
#include "process.h"
#include "reporter.h"
#include "ui.h"

namespace maestro {

// The run's front (front.h): only session.cpp needs it whole.
class WindowRun;

/**
 * The user's commands (commands.h), several on one line, each in the
 * project it builds: change proj, again, build, test and the words (help,
 * usage, tail, stop, unfreeze); none, the menu. Run from anywhere, it builds
 * the last project it was pointed at (`change proj -C <folder>` changes it),
 * and `again` runs the last build again.
 *
 * It talks to the user through a Ui: the menu and the questions on the
 * Ui's input thread, the spinner on its animation thread, so the work here
 * goes on while the menu waits for a key (the user, 2026-12-01: every
 * thread a std::jthread, waiting for an answer never freezes maestro).
 */
class Session : public Reporter {
 public:
  /**
   * The commands, run where maestro started, on host; ui and runner are
   * the caller's and outlive the session.
   */
  Session(Host host, Ui& ui, Runner& runner);

  /**
   * The commands of args one after another, until one fails: the exit code
   * of the last one run. With no args, the menu's.
   */
  int run_line(std::vector<std::string> args);

 private:
  int run(const Command& command);

  // The menu, its choices kept in the project's .maestro.yaml; the
  // arguments its button runs with, or nullopt for Ctrl+C.
  [[nodiscard]] std::expected<std::optional<std::vector<std::string>>,
                              std::string>
  from_menu();

  // change proj: the project every run builds from now on, or which it is.
  int run_one(const ChangeProject& command);
  // again: the last build, this project's (-C) or the last anywhere (-L).
  int run_one(const RepeatBuild& command);
  int run_one(const Build& command);
  // test: the project's tests, in the cloud or here (TestRun).
  int run_one(const RunTests& command);
  // help and usage print; tail and stop are Runs', unfreeze the boost's.
  int run_one(const Simple& command);
  // step: one build step, for the run's worker (`maestro step vcpkg
  // <preset>`), or the worker itself (`maestro step worker …`).
  int run_one(const StepRun& command);
  // doxy [open|close]: the project's Doxygen HTML served (DoxyHost); doxy
  // host <html> is the server itself.
  int run_one(const Doxy& command);
  int run_one(const Zips& command);
  // libs [name...]: owl-stl and vkl into their libs/ (LibraryBuild).
  int run_one(const Libs& command);
  // shaders [-c] [path...]: GLSL, HLSL and Slang to SPIR-V (ShaderBuild).
  int run_one(const Shaders& command);
  // sounds [-c] [path...]: .mp3, .wav... to Opus (SoundBuild).
  int run_one(const Sounds& command);

  // The paths of a line as typed, from the folder maestro was called in; none
  // is the project.
  std::expected<std::vector<std::filesystem::path>, std::string> source_paths(
      const std::vector<std::string>& typed);

  int build(const std::vector<std::string>& args, bool repeated);
  // The newest run's log as it grows (tail -F), its lines painted on a
  // terminal (LineColor), until Ctrl+C, which ends the following and not the
  // run.
  int tail();
  // maestro's MCP server on stdio (mcp.h), until the client goes.
  int mcp();
  // The system's hour against the internet's (onlineclock.h): what a run's
  // stamps show now, and how far apart they are. 1 without an answer.
  static int clock();
  // The newest run still going, stopped.
  static int stop();
  // Kotlin's compile daemons, stopped unless a Gradle build is running;
  // said through the Ui, so it can run while the menu is on the screen.
  void stop_idle_kotlin() const;

  // Before a build: the build dirs of the layout before 2026-12-03 moved
  // into build/ (BuildLayout), once.
  void move_build_dirs(const std::filesystem::path& project) const;
  // After a build that went well and was followed to its end (not
  // --background, whose worker still runs): each APK it signed copied to
  // ready-apk/ (ReadyApk), then the build's leftovers removed
  // (BuildCleanup), unless it built nothing here (the cloud, -k). started:
  // when the steps began, so an APK signed by an earlier run isn't copied
  // again.
  void after_build(const std::filesystem::path& project, const Options& options,
                   std::filesystem::file_time_type started) const;

  // Every build here and the last one anywhere, for again -C and -L.
  void record(const std::filesystem::path& project,
              const std::vector<std::string>& words) const;

  // The run (Front: the worker in a session of its own, its log
  // followed), with Kotlin's idle compile daemons stopped before and after
  // (KotlinDaemons).
  int front(const Options& options);
  // The run in the build's window (BuildWindow), on a terminal: the worker
  // started, the window until it is left, then the run's end as launch().
  int in_window(Front& front, const Options& options, std::string preset);
  // in_window()'s second half: a worker already going (started, or adopted)
  // followed in the build's window; what the window chose next in next_.
  int follow_in_window(Front& front, WindowRun& run, const Options& options,
                       std::string preset, const Front::Started& started);
  // `maestro` with no words while a build left in the background still goes
  // in the project's logs/ (the user, 2026-12-20: "ele tinha que abrir o que
  // já está aberto e retomar a compilação que já estava indo"): that run's
  // window again, following the same worker, in place of a fresh menu.
  // nullopt when there is none to open (or no terminal for the window).
  std::optional<int> reopen_running();
  // `maestro window`: reopen_running(), an error when there is none.
  int window();
  /** What `maestro self`'s own words chose (test, proot-fedora, --log). */
  struct SelfChoice {
    bool tests = false;
    bool proot = false;
    std::optional<std::filesystem::path> log;
  };
  // `maestro self [test] [proot-fedora] [--log <file>] [words…]`.
  int self(std::vector<std::string> args);
  // `maestro B` in a TypeScript project (npmbuild.h): its build, check and
  // deploy scripts, only -B and -L; on a terminal, in the build's window.
  int build_npm(const Options& options, const std::filesystem::path& project);
  // B in a library of the user's (owl-stl, vkl): compiled, in the build's
  // window on a terminal.
  int build_library(const Options& options,
                    const std::filesystem::path& project);
  // run, started already, in the build's window as title; what the window
  // chose next in next_ (Build again is B).
  int follow_child(WindowRun& run, const Front::Started& started,
                   const std::string& title);
  // That build started by itself on log (maestro B -L <log>), followed in
  // the build's window.
  int npm_in_window(const std::filesystem::path& project,
                    const std::filesystem::path& log);
  // `maestro self` on a terminal: started by itself on log, followed in
  // the build's window (Stop, Pause, Lock); the new one opened after it.
  int self_in_window(const SelfChoice& choice, bool other_binary,
                     const std::filesystem::path& self,
                     const std::filesystem::path& log,
                     std::vector<std::string> args);
  // The new maestro in this process's place, given args.
  int open_new(const std::filesystem::path& self,
               std::vector<std::string> args);
  // What the build's window's menu chose after the run: its words (empty:
  // the plain build).
  int run_next();
  // `maestro step worker <the build's options> --native-rerun --run-log
  // <log>`: the run itself (run_worker()), in the folder the front ran it
  // in, which is the project.
  int worker(const std::vector<std::string>& args);

  // Goes to the project the run builds: MAESTRO_PROJECT's, for this run
  // alone (buildmcp builds the tree it lives in); else the remembered one,
  // or the first time the one around the folder maestro started in,
  // remembered from then on.
  [[nodiscard]] std::expected<std::filesystem::path, std::string>
  enter_project();

  Host host_;
  Ui& ui_;
  Runner& runner_;
  std::filesystem::path start_;
  // What the menus' Projects tab compiles the libraries with.
  LibraryRuns libraries_;
  // The words the build's window's menu chose once the run had ended
  // (Build again, Tail…): run_line() runs them after the line's command.
  std::optional<std::vector<std::string>> next_;
};

}  // namespace maestro

#endif  // MAESTRO_SESSION_H
