"""The command line: every option has a letter, and they combine."""

from __future__ import annotations

import argparse

from .checks import CHECK_JOBS
from .common import MAX_JOBS, MIN_JOBS, on_pc
from .targets import (
    APK, APK_DEBUG, APK_MAX, APK_RELDEBUG, CLOUD, CLOUD_DEBUG,
    CLOUD_RELDEBUG, TERMUX, TERMUX_CLOUD, TERMUX_CLOUD_DEBUG,
    TERMUX_CLOUD_MAX, TERMUX_CLOUD_RELDEBUG, TERMUX_DEBUG, TERMUX_MAX,
    TERMUX_PREVIEW, TERMUX_RELDEBUG, Target, for_here,
)


USAGE = """\
examples:
  ./buildApk.py                     build, sign, install, open the APK
  ./buildApk.py -x                  the same with ThinLTO and -O3
                                    (build/build-max/)
  ./buildApk.py -xC                 -x, checked before installing (-C)
  ./buildApk.py -D                  the debuggable APK (…debug, debug key,
                                    C++ in Debug, build/build-debug/),
                                    beside the app
  ./buildApk.py -X                  the same debuggable APK, its C++ optimized
                                    with debug info (RelWithDebInfo,
                                    build/build-relwithdebinfo/)
  ./buildApk.py -bxl                -x, no boost (-b), then follow the log (-l)
  ./buildApk.py -xw                 -x, the browsers and YouTube left running
                                    (-w)
  ./buildApk.py -xMw                -x, the background apps closed first
                                    (FreeMemory.py), browsers and YouTube
                                    spared (-w)
  ./buildApk.py -xv                 -x with Gradle at info and the Maven tree
  ./buildApk.py -xn                 build and sign only, no install
  ./buildApk.py -xj2                two jobs at once, compile and checks
  ./buildApk.py -xad                also the ASTs as text and the API docs
  ./buildApk.py -xk                 only the checks, on build/build-max/ as
                                    it is
  ./buildApk.py -xka -o ytdlp       only src/ytdlp.cpp: its checks and AST
  ./buildApk.py -xkNa -o ytdlp      only its AST, no checks (-N)
  ./buildApk.py -tl                 for Termux:X11, then follow its log
  ./buildApk.py -tD                 for Termux:X11 in Debug (-tX:
                                    RelWithDebInfo; -tx: maximum)
  ./buildApk.py -tg                 for Termux:X11 by GitHub Actions
                                    (termux-docker), opened here; -tDg,
                                    -tXg, -txg its other builds
  ./buildApk.py -tAg                the four Termux builds from the cloud
  ./buildApk.py -p                  live QML preview on Termux:X11
  ./buildApk.py -g                  GitHub Actions builds; the phone signs
  ./buildApk.py -A                  every version, three apps side by side:
                                    the app, …debug (-D) and …reldebug (-X),
                                    signed and installed, none opened (the
                                    app at -x's optimization)
  ./buildApk.py -AO                 the same, the app at the plain preset
                                    (quicker to build, slower on the phone)
  ./buildApk.py -Ag                 the three from GitHub Actions, at once
  maestro unfreeze                  undo a boost a dead run left behind
  ./buildApk.py -T                  follow the newest run's log (Ctrl+C)
  ./buildApk.py -K                  stop the newest run (the boost undone)
  ./buildApk.py -xB                 start it in the background, give the
                                    terminal back (-T follows it later)

letters (combine the ones without a value; one with a value goes last, as
-xj2, or alone, as -o ytdlp):
  -t termux   -x max-optimization  -c clean      -n no-install  -r no-run
  -l log      -b no-boost          -u unfreeze   -f force       -p preview
  -g cloud    -P PORT              -C check      -N no-check    -a ast
  -i ir       -s asm               -d doc        -j JOBS        -o TEXT
  -k check-only                    -v verbose    -e usage       -T tail
  -K stop     -B background        -L FILE       -D debuggable  -h help
  -w browsers-on                   -X rel-with-deb-info
  -M free-memory                    -A all        -O opt-off

the run itself goes on in a process of its own, writing its log, which this
terminal follows (tail -F): Ctrl+C stops the run (the boost undone), a
second Ctrl+C gives the terminal back at once; -B leaves it running.
logs: every run, whole, in logs/buildApk-<preset>-<date>.log (the newest 20);
-v adds logs/maven-<preset>.txt, the Maven libraries as Gradle resolved them.
"""


def make_parser() -> argparse.ArgumentParser:
    """The command line: every option has a letter, and they combine."""
    parser = argparse.ArgumentParser(
        prog="maestro",
        description="Build the APK from the sources, check it and update it "
        "on the phone, or with --termux build the app for Termux:X11.",
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog="""\
steps: boost, clean, vcpkg, configure, java, build, maven, lint, sign,
install, open
  java (the APK only): the JDK, Gradle, the Maven repositories and
  libraries of android/build.gradle.kts, and Gradle's settings as they apply.
  maven (-v only): the libraries Gradle resolved, into logs/.
  lint (-C only): pyright, qmllint (untyped QML fails too), clangd --check,
  clang-tidy and clang-check --analyze on every file (only what changed
  runs again). A finding stops the run before anything is installed. -a,
  -i, -s and -d write each source's AST as text, LLVM IR and assembly in
  <build>/lint/, and the C++ API by Doxygen in <build>/doc/html/.

./buildApk.py --usage shows examples and every letter.""")
    flag = parser.add_argument
    flag("-t", "--termux", action="store_true",
         help="build for Termux:X11 (preset termux, in build/build-termux/) "
         "and open it there, instead of the APK")
    flag("-x", "--max-optimization", action="store_true",
         help="build with ThinLTO and -O3 (presets android-max and "
         "termux-max, in build/build-max/ and build/build-termux-max/)")
    flag("-c", "--clean", action="store_true",
         help="delete the build dir first, for a full rebuild")
    flag("-n", "--no-install", action="store_true",
         help="stop after signing the APK")
    flag("-r", "--no-run", action="store_true",
         help="don't open the app after installing (or, with --termux, "
         "after building)")
    flag("-l", "--log", action="store_true",
         help="follow the app's log after opening it")
    flag("-b", "--no-boost", action="store_true",
         help="don't freeze the other apps or switch the phone to high "
         "performance while building")
    flag("-w", "--browsers-on", action="store_true",
         help="leave the browsers (Firefox, Chrome, whatever opens any web "
         "link), YouTube and YouTube Music running while building: the "
         "boost freezes the other apps only")
    flag("-M", "--free-memory", action="store_true",
         help="close the phone's background apps before building "
         "(FreeMemory.py), as by hand; with --browsers-on the browsers, "
         "YouTube and YouTube Music stay")
    flag("-u", "--unfreeze", action="store_true",
         help="only undo a boost a dead run left behind")
    flag("-f", "--force", action="store_true",
         help="build even when the phone is hot")
    flag("-p", "--preview", action="store_true",
         help="build for Termux:X11 with live QML preview (preset "
         "termux-preview) and open it under qmlpreview: a saved .qml reloads "
         "in the running app")
    flag("-g", "--cloud", action="store_true",
         help="let GitHub Actions build the APK of GitHub's main "
         "(.github/workflows/build-apk.yml), then sign it here with its key "
         "and install it; with --termux the app for Termux:X11 "
         "(build-termux.yml, in termux-docker), opened here: no build on "
         "the phone")
    flag("-P", "--port",
         help="wireless debugging port, when Shizuku is down and mDNS finds "
         "nothing")
    flag("-C", "--check", action="store_true",
         help="after the build, the checks (pyright, qmllint, clangd, "
         "clang-tidy, clang-check); a finding stops the run before "
         "installing. Off by default since 2026-10-25")
    flag("-N", "--no-check", action="store_true",
         help="with --check-only: no checks, only the outputs asked (-a, "
         "-i, -s, -d)")
    flag("-a", "--ast", action="store_true",
         help="also write each source's AST as text (<build>/lint/ast/)")
    flag("-i", "--ir", action="store_true",
         help="also write each source's LLVM IR (<build>/lint/ir/)")
    flag("-s", "--asm", action="store_true",
         help="also write each source's assembly (<build>/lint/asm/)")
    flag("-d", "--doc", action="store_true",
         help="also write the C++ API by Doxygen (<build>/doc/html/)")
    flag("-j", "--jobs", type=int, metavar="N",
         help="jobs at once, for the compile and the checks (default: the "
         f"compile by free memory, {MIN_JOBS} to {MAX_JOBS}; the checks "
         f"{CHECK_JOBS})")
    flag("-o", "--only", action="append", default=[], metavar="TEXT",
         help="only the files whose path holds TEXT (src/ytdlp.cpp, or "
         "ytdlp; repeatable): their outputs (-a, -i, -s), and with "
         "--check-only their checks too (qmllint then only if TEXT names "
         "a .qml). A build with --check still checks everything")
    flag("-k", "--check-only", action="store_true",
         help="only the checks and outputs, on the build dir as it is: no "
         "build, no signing, no install")
    flag("-v", "--verbose", action="store_true",
         help="Gradle at info (each Maven download shows), every "
         "deprecation and whole stack traces; then the Maven libraries as "
         "resolved, into logs/")
    flag("-e", "--usage", action="store_true",
         help="show examples and every letter, and stop")
    flag("-B", "--background", "--no-tail", action="store_true",
         help="start the run and give the terminal back at once, without "
         "following its log (maestro tail follows it later)")
    flag("-L", "--log-file", metavar="FILE",
         help="the run's log there, instead of logs/buildApk-<preset>-<date>"
         ".log")
    flag("-D", "--debuggable", action="store_true",
         help="the debuggable APK instead of the app: package "
         "com.rocha.owlview.debug, \"OwlView (debug)\", signed "
         "with the debug key, its C++ in Debug with full debug info (preset "
         "android-debug, in build/build-debug/), installed beside the app "
         "with data of its own; with --termux, Termux:X11's Debug build "
         "(termux-debug)")
    flag("-X", "--rel-with-deb-info", action="store_true",
         help="the debuggable APK as --debuggable makes it (package "
         "com.rocha.owlview.debug, the debug key, beside the app), "
         "its C++ at -O2 with full debug info (RelWithDebInfo, preset "
         "android-relwithdebinfo, in build/build-relwithdebinfo/), package "
         "com.rocha.owlview.reldebug; with --termux, Termux:X11's "
         "RelWithDebInfo build (termux-reldbg)")
    flag("-A", "--all", action="store_true",
         help="every version, three apps side by side: the app (always "
         "its --max-optimization build), --debuggable's "
         "(…owlview.debug) and --rel-with-deb-info's "
         "(…owlview.reldebug), each signed with its key and installed, "
         "none opened; with --cloud the three built by GitHub Actions at "
         "once")
    flag("-O", "--opt-off", action="store_true",
         help="with --all, the app at its plain preset (android, in "
         "build/build-no-op/) instead of --max-optimization's: quicker to "
         "build, slower on the phone")
    flag("-K", "--stop", action="store_true",
         help="stop the newest run still going (its worker, ninja, the "
         "compilers and the check tools), the boost undone")
    flag("-T", "--tail", action="store_true",
         help="follow the newest run's log in logs/ as it grows (tail -F), "
         "e.g. a build running elsewhere; Ctrl+C stops")
    # Added by the front when it starts the worker: no questions there (see
    # adb_serial).
    flag("--native-rerun", action="store_true", help=argparse.SUPPRESS)
    # The container's run log, which the native re-run goes on writing.
    flag("--run-log", help=argparse.SUPPRESS)
    return parser


class CommandLine:
    """The arguments, checked against each other, and the target they
    name."""

    def __init__(self, argv: list[str] | None = None) -> None:
        self.parser = make_parser()
        self.args = self.parser.parse_args(argv)

    def error(self, message: str) -> None:
        self.parser.error(message)  # Exits with 2.

    def check(self) -> None:
        """Stops (exit 2) on options that don't go together."""
        args = self.args
        args.termux = args.termux or args.preview
        outputs = args.ast or args.ir or args.asm
        # The cloud's APK is always the maximum optimization's
        # (android-ci-max); Termux's comes in each of its four builds.
        if args.cloud and (args.preview or args.clean or args.check_only):
            self.error("--cloud builds on GitHub: not with --preview, "
                       "--clean or --check-only")
        if args.termux and (args.no_install or args.port or args.verbose):
            self.error("--no-install, --port and --verbose are for the APK, "
                       "not --termux (no Gradle there)")
        if args.cloud and (outputs or args.doc or args.check):
            self.error("--check, --ast, --ir, --asm and --doc need a build "
                       "here, not --cloud (its own qmllint and clang-tidy run "
                       "there)")
        if args.only and not (args.check_only or outputs):
            self.error("--only narrows the outputs (--ast, --ir, --asm), and "
                       "with --check-only the checks: alone it would do "
                       "nothing")
        if args.check_only and args.clean:
            self.error("--check-only checks the build dir as it is: not "
                       "--clean")
        if args.check_only and args.no_check and not (outputs or args.doc):
            self.error("--check-only --no-check without --ast, --ir, --asm "
                       "or --doc has nothing to do")
        if args.jobs is not None and args.jobs < 1:
            self.error("--jobs takes 1 or more")
        if args.all and (args.preview or args.check_only or args.log or
                         args.debuggable or args.rel_with_deb_info):
            self.error("--all makes every build (the APKs, or with --termux "
                       "Termux's four), opening none: not with --preview, "
                       "--check-only or --log, nor --debuggable or "
                       "--rel-with-deb-info (they are in it)")
        if args.opt_off and (not args.all or args.cloud or
                             args.max_optimization):
            self.error("--opt-off takes --all's app off -x's optimization: "
                       "only with --all, and not with --cloud (the cloud's "
                       "is always at -x's) nor --max-optimization")
        if args.debuggable and (args.preview or args.max_optimization):
            self.error("--debuggable is a Debug build: not with --preview or "
                       "--max-optimization")
        if args.rel_with_deb_info and (args.preview or
                                       args.max_optimization or
                                       args.debuggable):
            self.error("--rel-with-deb-info is a RelWithDebInfo build: not "
                       "with --preview, --max-optimization or --debuggable")
        if args.browsers_on and (args.no_boost or args.cloud):
            self.error("--browsers-on keeps the browsers out of the boost: "
                       "not with --no-boost or --cloud, which boost nothing")
        if args.free_memory and args.cloud:
            self.error("--free-memory makes room for a build here: not with "
                       "--cloud")
        if on_pc() and (args.termux or args.unfreeze or args.browsers_on or
                        args.free_memory):
            self.error("on the PC (no Termux here) it builds the APK with the "
                       "presets pc-*: --termux, --preview, --unfreeze, "
                       "--browsers-on and --free-memory are the phone's")
        if args.background and args.log:
            self.error("--background gives the terminal back: nothing would "
                       "follow --log there")

    def targets(self) -> list[Target]:
        """The presets the arguments name: one, or with --all the app's and
        both debuggable APKs', in that order."""
        args = self.args
        if not args.all:
            return [self.target()]
        if args.termux:
            if args.cloud:
                return [TERMUX_CLOUD, TERMUX_CLOUD_DEBUG, TERMUX_CLOUD_MAX,
                        TERMUX_CLOUD_RELDEBUG]
            return [TERMUX, TERMUX_DEBUG, TERMUX_MAX, TERMUX_RELDEBUG]
        if args.cloud:
            return [CLOUD, CLOUD_DEBUG, CLOUD_RELDEBUG]
        # The app always at -x's optimization (the user's request of
        # 2026-11-20: the version kept on the phone is the fast one).
        # --opt-off: the plain preset, quicker to build.
        app = APK if args.opt_off else APK_MAX
        return [for_here(app), for_here(APK_DEBUG), for_here(APK_RELDEBUG)]

    def target(self) -> Target:
        """The preset the arguments name (with --all, the first)."""
        args = self.args
        if args.preview:
            return TERMUX_PREVIEW
        if args.termux:
            if args.debuggable:
                return TERMUX_CLOUD_DEBUG if args.cloud else TERMUX_DEBUG
            if args.rel_with_deb_info:
                return TERMUX_CLOUD_RELDEBUG if args.cloud else TERMUX_RELDEBUG
            if args.max_optimization:
                return TERMUX_CLOUD_MAX if args.cloud else TERMUX_MAX
            return TERMUX_CLOUD if args.cloud else TERMUX
        if args.cloud:
            if args.debuggable:
                return CLOUD_DEBUG
            return CLOUD_RELDEBUG if args.rel_with_deb_info else CLOUD
        if args.debuggable:
            return for_here(APK_DEBUG)
        if args.rel_with_deb_info:
            return for_here(APK_RELDEBUG)
        return for_here(APK_MAX if args.max_optimization else APK)
