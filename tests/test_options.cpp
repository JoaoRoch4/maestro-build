// SPDX-License-Identifier: BSD-3-Clause

#include <PCH.h>

#include "options.h"
#include "target.h"

using namespace maestro;

namespace {

Options parsed(std::vector<std::string> args) {
  auto result = parse_args(args);
  INFO((result ? std::string() : result.error()));
  REQUIRE(result.has_value());
  return *result;
}

std::string parse_error(std::vector<std::string> args) {
  auto result = parse_args(args);
  REQUIRE_FALSE(result.has_value());
  return result.error();
}

std::string check_error(std::vector<std::string> args, bool on_pc = false) {
  Options options = parsed(std::move(args));
  auto error = check(options, on_pc);
  REQUIRE(error.has_value());
  return *error;
}

}  // namespace

TEST_CASE("letters combine, and one with a value goes last", "[options]") {
  Options options = parsed({"-xj2"});
  CHECK(options.has("max-optimization"));
  CHECK(options.value("jobs") == "2");

  options = parsed({"-xka", "-o", "ytdlp"});
  CHECK(options.has("max-optimization"));
  CHECK(options.has("check-only"));
  CHECK(options.has("ast"));
  CHECK(options.values("only") == std::vector<std::string>{"ytdlp"});
}

TEST_CASE("words: a long name without dashes, whole or by a unique prefix",
          "[options]") {
  Options options = parsed({"-b", "max", "log"});
  CHECK(options.has("no-boost"));
  CHECK(options.has("max-optimization"));
  CHECK(options.has("log"));
  CHECK_FALSE(options.has("log-file"));

  options = parsed({"debug", "jobs", "3", "only", "log"});
  CHECK(options.has("debuggable"));
  CHECK(options.value("jobs") == "3");
  // A value option takes the next word as it is, even an option's name.
  CHECK(options.values("only") == std::vector<std::string>{"log"});
  CHECK_FALSE(options.has("log"));

  CHECK(parsed({"port=5555"}).value("port") == "5555");
  // An unknown word is refused by its name ("maxx" starts --maxxxl now).
  CHECK(parse_error({"maxy"}).find("maxy") != std::string::npos);
  CHECK(parse_error({"no"}).find("ambiguous") != std::string::npos);
}

TEST_CASE("long options: whole, by a unique prefix, with = or a value after",
          "[options]") {
  CHECK(parsed({"--max"}).has("max-optimization"));
  // "max" is -x's own name, not a prefix of -x's and -z's (2026-12-12).
  CHECK(parsed({"max"}).has("max-optimization"));
  CHECK_FALSE(parsed({"--max"}).has("maxxxl"));
  CHECK(parsed({"--maxx"}).has("maxxxl"));
  CHECK(parsed({"maxxxl"}).has("maxxxl"));
  CHECK(parsed({"--no-tail"}).has("background"));
  CHECK(parsed({"--port=5555"}).value("port") == "5555");
  CHECK(parsed({"--log-file", "x.log"}).value("log-file") == "x.log");
  CHECK(parsed({"-o", "a", "--only", "b"}).values("only") ==
        std::vector<std::string>{"a", "b"});
  CHECK(parsed({"-j", "2", "-j", "4"}).value("jobs") == "4");

  CHECK(parse_error({"--no"}).find("ambiguous option: --no could match") !=
        std::string::npos);
  CHECK(parse_error({"-q"}) == "unrecognized arguments: -q");
  CHECK(parse_error({"-j"}) == "argument -j/--jobs: expected one argument");
  CHECK(parse_error({"-o", "-x"}) ==
        "argument -o/--only: expected one argument");
  CHECK(parse_error({"-jx"}) == "argument -j/--jobs: invalid int value: 'x'");
  CHECK(parse_error({"--log=1"}) ==
        "argument -l/--log: ignored explicit argument '1'");
}

TEST_CASE("the rules between options, in cli.py's words", "[options]") {
  CHECK(check_error({"-gp"}).starts_with(
      "--cloud builds on GitHub: not with --preview"));
  CHECK(check_error({"-gc"}).starts_with("--cloud builds on GitHub"));
  CHECK(check_error({"-tn"}).starts_with("--no-install, --port and --verbose"));
  CHECK(check_error({"-gC"}).starts_with("--check, --ast, --ir, --asm and"));
  CHECK(check_error({"-o", "x"}).starts_with("--only narrows the outputs"));
  CHECK(check_error({"-kc"}).starts_with("--check-only checks the build dir"));
  CHECK(check_error({"-kN"}).starts_with("--check-only --no-check without"));
  CHECK(check_error({"-j0"}) == "--jobs takes 1 or more");
  CHECK(check_error({"-AD"}).starts_with("--all makes every build"));
  CHECK(check_error({"-Al"}).starts_with("--all makes every build"));
  CHECK(check_error({"-Ap"}).starts_with("--all makes every build"));
  CHECK(check_error({"-O"}).starts_with("--opt-off takes --all's app off"));
  CHECK(check_error({"-AOg"}).starts_with("--opt-off takes --all's app off"));
  CHECK(check_error({"-AOx"}).starts_with("--opt-off takes --all's app off"));
  CHECK(check_error({"-Dp"}).starts_with("--preview is Termux:X11's quick"));
  CHECK(check_error({"-Xp"}).starts_with("--preview is Termux:X11's quick"));
  CHECK(check_error({"-xDl"}).starts_with("-x, -z, -D and -X together are"));
  CHECK(check_error({"-XDk"}).starts_with("-x, -z, -D and -X together are"));
  // -z, OwlView's *-maxxxl (2026-12-11): not one of --all's, not the
  // preview's quick build, and with no pc-* twin on the PC.
  CHECK(check_error({"-Az"}).starts_with("--all makes every build"));
  // -O needs --all, which -z refuses first.
  CHECK(check_error({"-AOz"}).starts_with("--all makes every build"));
  CHECK(check_error({"-pz"}).starts_with("--preview is Termux:X11's quick"));
  CHECK(check_error({"-zl", "-x"}).starts_with("-x, -z, -D and -X together"));
  CHECK(check_error({"-z"}, true).starts_with("--maxxxl builds OwlView's"));
  CHECK(check_error({"-wb"}).starts_with("--browsers-on keeps the browsers"));
  CHECK(check_error({"-Mg"}).starts_with("--free-memory makes room"));
  CHECK(check_error({"-t"}, true).starts_with("on the PC (no Termux here)"));
  CHECK(check_error({"-Bl"}).starts_with("--background gives the terminal"));

  Options options = parsed({"-p"});
  CHECK_FALSE(check(options, false).has_value());
  CHECK(options.has("termux"));  // --preview is a --termux build.

  // Termux:X11 in the cloud went with termux-docker (2026-12-06).
  CHECK(check_error({"-tg"}).starts_with("--termux --cloud"));
  CHECK(check_error({"-Atg"}).starts_with("--termux --cloud"));
  CHECK(check_error({"-pg"}).starts_with("--cloud builds on GitHub"));

  // What cli.py has allowed since 2026-11-20: Termux's Debug and
  // RelWithDebInfo builds.
  for (const auto& allowed : std::vector<std::vector<std::string>>{{"-tD"},
                                                                   {"-tX"},
                                                                   {"-gD"},
                                                                   {"-gX"},
                                                                   {"-xXD"},
                                                                   {"-txXD"},
                                                                   {"-gXD"},
                                                                   {"-A"},
                                                                   {"-AO"},
                                                                   {"-Ag"},
                                                                   {"-At"},
                                                                   {"-Ax"},
                                                                   {"-z"},
                                                                   {"-tz"},
                                                                   {"-gz"},
                                                                   {"-xz"},
                                                                   {"-gzD"}}) {
    Options it = parsed(allowed);
    INFO(allowed.front());
    CHECK_FALSE(check(it, false).has_value());
  }
}

TEST_CASE("the preset the options name", "[options]") {
  auto target = [](std::vector<std::string> args, bool on_pc = false) {
    Options options = parsed(std::move(args));
    REQUIRE_FALSE(check(options, on_pc).has_value());
    return target_for(options, on_pc);
  };
  // Every build dir in build/ (buildapk/targets.py's BUILD_ROOT, since
  // 2026-12-03); the everyday one is build/build-no-op.
  CHECK(target({}) ==
        Target{"android", "build/build-no-op", "C++, QML, Gradle"});
  CHECK(target({"-x"}).preset == "android-max");
  CHECK(target({"-x"}).build_dir == "build/build-max");
  CHECK(target({"-t"}).preset == "termux");
  CHECK(target({"-tx"}).build_dir == "build/build-termux-max");
  CHECK(target({"-p"}).preset == "termux-preview");
  CHECK(target({"-D"}) == Target{"android-debug", "build/build-debug",
                                 "C++ (Debug), QML, Gradle", true});
  CHECK(target({"-X"}) ==
        Target{"android-relwithdebinfo", "build/build-relwithdebinfo",
               "C++ (RelWithDebInfo), QML, Gradle", true, ".reldebug"});
  CHECK(target({"-tD"}) ==
        Target{"termux-debug", "build/build-termux-debug", "C++ (Debug), QML"});
  CHECK(target({"-tX"}) == Target{"termux-reldbg", "build/build-termux-reldbg",
                                  "C++ (RelWithDebInfo), QML"});
  CHECK(target({"-g"}) == Target{"android-ci-max", "build/build-cloud",
                                 "GitHub Actions", false, ".debug", "release"});
  CHECK(target({"-gD"}) == Target{"android-ci-debug", "build/build-cloud-debug",
                                  "GitHub Actions", true, ".debug", "debug"});
  CHECK(target({"-gX"}) ==
        Target{"android-ci-relwithdebinfo", "build/build-cloud-relwithdebinfo",
               "GitHub Actions", true, ".reldebug", "relDbg"});
  CHECK(target({"-z"}) ==
        Target{"android-maxxxl", "build/build-maxxxl", "C++, QML, Gradle"});
  CHECK(target({"-tz"}) ==
        Target{"termux-maxxxl", "build/build-termux-maxxxl", "C++, QML"});
  CHECK(target({"-gz"}) == Target{"android-ci-maxxxl",
                                  "build/build-cloud-maxxxl", "GitHub Actions",
                                  false, ".debug", "maxxxl"});
  CHECK(target({"-gz"}, true).preset == "android-ci-maxxxl");
  CHECK(target({"-x"}, true).preset == "pc-android-max");
  CHECK(target({"-X"}, true).preset == "pc-android-relwithdebinfo");
  CHECK(target({}, true).build_dir == "build/build-no-op");
  CHECK(target({"-t"}).uses_gradle() == false);
  CHECK(target({"-t"}).is_termux());
  CHECK_FALSE(target({"-g"}).is_termux());
  CHECK(target({}).unsigned_apk() ==
        "build/build-no-op/android-build/build/outputs/apk/release/"
        "android-build-release-unsigned.apk");
  CHECK(target({"-D"}).unsigned_apk() ==
        "build/build-debug/android-build/build/outputs/apk/debug/"
        "android-build-debug.apk");
  CHECK(target({}).aligned_apk() ==
        "build/build-no-op/android-build/MediaPlayerApp-aligned.apk");
  CHECK(target({}).signed_apk() ==
        "build/build-no-op/android-build/MediaPlayerApp-signed.apk");
  CHECK(target({"-X"}).signed_apk() ==
        "build/build-relwithdebinfo/android-build/"
        "MediaPlayerApp-reldebug-signed.apk");
}

// Not "--all…": a test name starting with "--" is an option to ctest's run.
TEST_CASE("all (--all): every version, in cli.py's order", "[options]") {
  auto presets = [](std::vector<std::string> args, bool on_pc = false) {
    Options options = parsed(std::move(args));
    REQUIRE_FALSE(check(options, on_pc).has_value());
    std::vector<std::string> names;
    for (const Target& target : targets_for(options, on_pc)) {
      names.push_back(target.preset);
    }
    return names;
  };
  using Names = std::vector<std::string>;
  CHECK(presets({}) == Names{"android"});
  CHECK(presets({"-x"}) == Names{"android-max"});
  // The app always at -x's optimization (2026-11-20), -O its plain preset.
  CHECK(presets({"-A"}) ==
        Names{"android-max", "android-debug", "android-relwithdebinfo"});
  CHECK(presets({"-Ax"}) ==
        Names{"android-max", "android-debug", "android-relwithdebinfo"});
  CHECK(presets({"-AO"}) ==
        Names{"android", "android-debug", "android-relwithdebinfo"});
  CHECK(presets({"-A"}, true) == Names{"pc-android-max", "pc-android-debug",
                                       "pc-android-relwithdebinfo"});
  CHECK(presets({"-Ag"}) == Names{"android-ci-max", "android-ci-debug",
                                  "android-ci-relwithdebinfo"});
  CHECK(presets({"-At"}) ==
        Names{"termux", "termux-debug", "termux-max", "termux-reldbg"});
  // -x, -D and -X together: a queue, one build per letter, in --all's
  // order (the user, 2026-12-06: "xXD funcionar com o maestro fazendo uma
  // fila de builds em vez de recusar").
  CHECK(presets({"-xXD"}) ==
        Names{"android-max", "android-debug", "android-relwithdebinfo"});
  CHECK(presets({"-XD"}) == Names{"android-debug", "android-relwithdebinfo"});
  CHECK(presets({"-xD"}, true) == Names{"pc-android-max", "pc-android-debug"});
  CHECK(presets({"-txX"}) == Names{"termux-max", "termux-reldbg"});
  CHECK(presets({"-gxXD"}) == Names{"android-ci-max", "android-ci-debug",
                                    "android-ci-relwithdebinfo"});
  CHECK(presets({"-D"}) == Names{"android-debug"});
  // -z queues after -x (2026-12-11).
  CHECK(presets({"-xz"}) == Names{"android-max", "android-maxxxl"});
  CHECK(presets({"-zD"}) == Names{"android-maxxxl", "android-debug"});
  CHECK(presets({"-txz"}) == Names{"termux-max", "termux-maxxxl"});
  CHECK(presets({"-gzD"}) == Names{"android-ci-maxxxl", "android-ci-debug"});
  Options options = parsed({"-At"});
  REQUIRE_FALSE(check(options, false).has_value());
  CHECK(targets_for(options, false).back().build_dir ==
        "build/build-termux-reldbg");
}

TEST_CASE("the variant: the app, or the debuggable APK beside it",
          "[options]") {
  // The project's packages (read_packages(), tests/test_packages.cpp):
  // OwlView's.
  const Packages owlview{"com.rocha.owlview", "com.example.qtmediaplayer"};
  Variant app{false};
  CHECK(app.package(owlview) == "com.rocha.owlview");
  CHECK(app.activity(owlview) ==
        "com.rocha.owlview/com.example.qtmediaplayer.PlayerActivity");
  CHECK(app.keystore("/h") == "/h/.android/release.keystore");
  CHECK(app.key_alias() == "release");
  CHECK(app.keystore_pass("/h") == "file:/h/.android/release.pass");

  Variant debug{true};
  CHECK(debug.package(owlview) == "com.rocha.owlview.debug");
  CHECK(debug.activity(owlview) ==
        "com.rocha.owlview.debug/"
        "com.example.qtmediaplayer.PlayerActivity");
  CHECK(debug.signed_name() == "MediaPlayerApp-debug-signed.apk");
  CHECK(debug.aligned_name() == "MediaPlayerApp-debug-aligned.apk");
  CHECK(debug.key_alias() == "androiddebugkey");
  CHECK(debug.keystore_pass("/h") == "pass:android");

  // -X's, a third app beside the other two (2026-11-20).
  Variant reldebug{true, ".reldebug"};
  CHECK(reldebug.package(owlview) == "com.rocha.owlview.reldebug");
  CHECK(reldebug.activity(owlview) ==
        "com.rocha.owlview.reldebug/"
        "com.example.qtmediaplayer.PlayerActivity");
  CHECK(reldebug.signed_name() == "MediaPlayerApp-reldebug-signed.apk");
  CHECK(reldebug.aligned_name() == "MediaPlayerApp-reldebug-aligned.apk");
  CHECK(reldebug.keystore("/h") == "/h/.android/debug.keystore");
}

TEST_CASE("the composed arguments give the same options back", "[options]") {
  Options options = parsed({"-xlb", "-j", "2", "-o", "a", "-o", "b"});
  std::vector<std::string> args = compose_args(options);
  CHECK(args == std::vector<std::string>{"max-optimization", "log", "no-boost",
                                         "jobs", "2", "only", "a", "only",
                                         "b"});
  CHECK(parsed(args) == options);

  // For the worker: the same, with the dashes.
  options = parsed({"max", "jobs", "2", "only", "-x"});
  args = compose_args(options, Spelling::kDashes);
  CHECK(args == std::vector<std::string>{"--max-optimization", "--jobs", "2",
                                         "--only=-x"});
  CHECK(parsed(args) == options);
}

TEST_CASE("a clean build isn't what the next one repeats", "[options]") {
  // Only --clean goes: the rest is the user's way of building.
  CHECK(maestro::for_next_build(parsed({"-xc", "-j", "2"})) ==
        parsed({"-x", "-j", "2"}));
  CHECK(maestro::for_next_build(parsed({"-xf"})) == parsed({"-xf"}));
}

TEST_CASE("the worker gets the options, without maestro's own", "[options]") {
  // -T is the front's (the tests after the build): the worker never runs
  // it.
  CHECK(worker_args(parsed({"-xT", "-j", "2"})) ==
        std::vector<std::string>{"--max-optimization", "--jobs", "2"});
  CHECK(worker_args(parsed({"test-after"})).empty());
  CHECK(worker_args(parsed({"-tC", "-o", "x"})) ==
        std::vector<std::string>{"--termux", "--check", "--only", "x"});
}

TEST_CASE("what became a word is no build option", "[options]") {
  // help, usage, tail, stop and unfreeze are commands now (commands.h): -T
  // is the tests after the build, and the others are gone from the letters.
  CHECK(parsed({"-T"}).has("test-after"));
  for (const char* gone : {"-h", "-e", "-K", "-u", "-E", "-W", "--tail",
                           "--stop", "--native-rerun"}) {
    INFO(gone);
    CHECK_FALSE(parse_args(std::vector<std::string>{gone}).has_value());
  }
  CHECK(find_option("help") == nullptr);
  CHECK(find_option("unfreeze") == nullptr);
  CHECK(check_error({"-TB"}).starts_with("--test-after tests what the build"));
  CHECK(check_error({"-Tk"}).starts_with("--test-after tests what the build"));
}

TEST_CASE("a shell line, quoted only where needed", "[options]") {
  std::vector<std::string> args = {"maestro", "max", "only", "a b", "it's"};
  CHECK(shell_join(args) == "maestro max only 'a b' 'it'\\''s'");
}

TEST_CASE("every option of the table is found by its names", "[options]") {
  for (const OptionSpec& spec : option_table()) {
    CHECK(find_option(spec.name) == &spec);
    if (!spec.alias.empty()) CHECK(find_option(spec.alias) == &spec);
  }
  CHECK(find_option("nothing") == nullptr);
}

TEST_CASE("help adb: how maestro reaches the phone, and adb by hand",
          "[options]") {
  // The user, 2026-12-07: "registra isso no maestro help adb", after a
  // manual adb connect beside mDNS listed the phone twice.
  const std::string_view page = adb_help_text();
  CHECK(page.contains("maestro pair CODE [PORT]"));
  CHECK(page.contains("failed to connect"));
  CHECK(page.contains("more than one device/emulator"));
  CHECK(page.contains("adb disconnect IP:PORT"));
  // The page is named where the commands are listed.
  CHECK(help_text().contains("maestro help adb"));
  CHECK(usage_text().contains("maestro help adb"));
}
