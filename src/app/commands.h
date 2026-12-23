// SPDX-License-Identifier: BSD-3-Clause

// maestro's command line as commands, several on one line (the user,
// 2026-12-01: "maestro A -argumentoA B -argb na mesma linha"), each with
// letters of its own ("pra cada palavra tem seus próprios -letra"): `-C` is
// a folder after change proj, this project after again, and --check in a
// build (build, or B for short). What buildApk.py had as options (-h, -e,
// -T, -K, -u) are words here ("tail vira keyword").

#ifndef MAESTRO_COMMANDS_H
#define MAESTRO_COMMANDS_H

#include <PCH.h>

namespace maestro {

/**
 * The project every run builds from now on. `change proj -C <folder>`, also
 * with -C glued to the folder, --directory or the folder alone; without one
 * it only shows the project.
 */
struct ChangeProject {
  std::optional<std::string> folder;

  bool operator==(const ChangeProject&) const = default;
};

/** Which build `again` runs again. */
enum class Repeat {
  kCurrent, /**< -C, current (the default): this project's last build. */
  kLast,    /**< -L, last: the last build anywhere, in its project. */
};

/** The last build again, its words as they ran (`maestro again`). */
struct RepeatBuild {
  Repeat which = Repeat::kCurrent;

  bool operator==(const RepeatBuild&) const = default;
};

/**
 * A build with buildApk.py's options, as parse_args() reads them: the
 * arguments up to the next command, after `build` (or `B`, the same) or with
 * no command word before them.
 */
struct Build {
  std::vector<std::string> args;

  bool operator==(const Build&) const = default;
};

/** Where `test` runs the project's tests. */
enum class TestWhere {
  kCloud, /**< -g, cloud (the default): the Tests run of GitHub's branch. */
  kLocal, /**< -l, local: here, natively, from the project's tests/. */
};

/**
 * The project's tests (`maestro test`, and -T after a build): GitHub's
 * Tests run of this branch, or here with -l, -R naming the ones to run.
 */
struct RunTests {
  TestWhere where = TestWhere::kCloud;
  std::optional<std::string> only; /**< -R: ctest's regex, here only. */

  bool operator==(const RunTests&) const = default;
};

/** The words that take no letters of their own. */
enum class Word {
  kHelp,     /**< help, -h, --help: the build's options. */
  kHelpAdb,  /**< help adb: how maestro reaches the phone, and adb by hand. */
  kUsage,    /**< usage: the commands, their letters and examples. */
  kTail,     /**< tail: follows the newest run's log (buildApk.py's -T). */
  kWindow,   /**< window: the running build's window, opened again. */
  kStop,     /**< stop: stops the newest run (-K). */
  kUnfreeze, /**< unfreeze: only undoes a dead run's boost (-u). */
  kMcp,      /**< mcp: maestro's MCP server on stdio (mcp.h). */
  kClock,    /**< clock: the system's hour against the web's (onlineclock.h). */
};

/** One of the words that take nothing (Word). */
struct Simple {
  Word word = Word::kHelp;

  bool operator==(const Simple&) const = default;
};

/**
 * One step of a build, run alone (`maestro step <name> <args…>`): what the
 * run's worker (worker.h) runs for each step, as `maestro step vcpkg
 * <preset>`, and the worker itself (`maestro step worker …`). Every
 * argument after the name is the step's, so it ends the line.
 */
struct StepRun {
  std::string name;
  std::vector<std::string> args;
  bool operator==(const StepRun&) const = default;
};

/**
 * The APK's yt-dlp and gallery-dl zips alone, made by make (the user,
 * 2026-12-20: "Faz o maestro compilar o gallerydl e ytpdl com o make"):
 * `zips [letters]`, the build's letters choosing the preset(s) whose build
 * dir builds the project's ytdlp_zipapp and gallerydl_zip targets.
 */
struct Zips {
  std::vector<std::string> args;
  bool operator==(const Zips&) const = default;
};

/**
 * owl-stl and vkl compiled into their libs/ (LibraryBuild): `libs [name…]`,
 * the named ones, or the outdated ones without a name.
 */
struct Libs {
  std::vector<std::string> names;
  /** --log: what it prints goes to this file (the build's window reads it). */
  std::optional<std::string> log;
  bool operator==(const Libs&) const = default;
};

/**
 * The project's GLSL, HLSL and Slang to SPIR-V (ShaderBuild; the user,
 * 2026-12-22: "Faz o maestro compilar glsl hlsl e slang"): `shaders [-c]
 * [path…]`, the paths being folders and files of any project.
 */
struct Shaders {
  std::vector<std::string> paths;
  /** -c: even what is current. */
  bool again = false;
  bool operator==(const Shaders&) const = default;
};

/**
 * The project's sounds to Opus (SoundBuild; the user, 2026-12-23: "Faz o
 * marstro compilar os sons"): `sounds [-c] [path…]`, as shaders.
 */
struct Sounds {
  std::vector<std::string> paths;
  /** -c: even what is current. */
  bool again = false;
  bool operator==(const Sounds&) const = default;
};

/** What `doxy` does with the project's Doxygen HTML. */
enum class DoxyAction {
  kOpen,  /**< open (the default): the host up, then the Firefox on it. */
  kClose, /**< close: the host stopped. */
  kHost,  /**< host <html>: the host itself, the process open starts. */
};

/**
 * maestro as the host of the project's Doxygen HTML (the user, 2026-12-09:
 * "faz o maestro doxy open firefox", "e o maestro vira o host", "ai tambem
 * maestro doxy close"): `doxy [open|close]`, and `doxy host <html>` for
 * the process that serves it (DoxyHost).
 */
struct Doxy {
  DoxyAction action = DoxyAction::kOpen;
  std::optional<std::string> html; /**< host's folder. */
  bool operator==(const Doxy&) const = default;
};

using Command =
    std::variant<ChangeProject, RepeatBuild, Build, Simple, RunTests, StepRun,
                 Doxy, Zips, Libs, Shaders, Sounds>;

/**
 * The commands of one line, in order; each runs when the one before it
 * succeeded. The build's options at the start need no word ("maestro max
 * log"); after another command, each starts with its word (`build` or `B`,
 * `change`, `again`, `test`, `tail`...), and an argument that isn't its own
 * is an
 * error. A
 * command word ends a build's options, unless an option before it waits for
 * its value (`only B`). The error names the command and its usage.
 */
[[nodiscard]] std::expected<std::vector<Command>, std::string> parse_line(
    std::span<const std::string> args);

}  // namespace maestro

#endif  // MAESTRO_COMMANDS_H
