"""Builds the APK from the C++ and QML sources and updates it on the phone.

With --termux it builds the app for Termux:X11 instead (preset termux, in
build/build-termux/: Termux's own Qt, as a Linux app) and opens it there with
run-termux.sh; sign and install don't apply.

Steps, each timed:
  boost      unless --no-boost, for the steps up to the build: battery saver
             off and ColorOS's high performance mode on; the apps running
             force-stopped and suspended (pm suspend), but for Termux, the
             security and VPN apps, the home screen, the keyboard and what
             plays sound; cached processes killed. Undone afterwards (step
             unboost), even on failure; a run that dies leaves
             .buildApk-boost.json, which the next run (or --unfreeze) undoes;
  clean      with --clean, or when the build dir was configured with another
             toolchain than the preset's (CMake ignores a new one on an
             existing cache);
  vcpkg      vcpkg.json's libraries, built by Termux's vcpkg for the preset's
             triplet (arm64-android36 with the NDK; arm64-termux for --termux)
             into <build dir>/vcpkg_installed, when the manifest or the preset
             changed since the last install; each port's buildtrees/ and
             packages/ emptied once installed (--clean-*-after-build).
             The preset's toolchain (vcpkg.cmake) runs the same install at
             every CMake run, but only into a log file: here it shows, and
             CMake then finds everything installed;
  configure  cmake --preset <preset>, only when there is no CMake cache yet or
             CMakePresets.json changed since (ninja reruns CMake by itself when
             a CMakeLists.txt, vcpkg.json or vcpkg-configuration.json changes);
  java       for the APK: the JDK (java -version, JAVA_HOME), the Gradle
             wrapper's version, the Maven repositories and libraries of
             android/build.gradle.kts, and Gradle's settings as they apply
             (~/.gradle/gradle.properties wins over the project's);
  build      cmake --build --preset <preset>: C++, QML and, for the APK,
             androiddeployqt and Gradle (target apk). Retried once when ld.lld
             dies with Android's random "Pointer tag ... was truncated" abort.
             When Gradle fails, the end of its daemon's log too (the JVM's own
             errors land there);
  maven      with --verbose: the Maven libraries as Gradle resolved them,
             versions and what pulled each in, into logs/maven-<preset>.txt;
  lint       the checks, in this script (lint.py and cmake/checks.py until
             2026-10-25): qmllint (untyped QML fails too), clangd --check,
             clang-tidy and clang-check --analyze on every file (those that
             changed: the rest keep their result); a finding stops the run,
             nothing is installed. --no-check skips it; --ast, --ir, --asm
             and --doc also write each source's AST as text, LLVM IR,
             assembly, or the API by Doxygen. --check-only runs this step
             alone, on the build dir as it is, and --only narrows it. Before
             all of it, in the container: pyright in strict mode on the
             project's Python (pyrightconfig.json);
  sign       apksigner with the release key (Termux's
             ~/.android/release.keystore, its password in release.pass);
  install    adb install -r -g (every runtime permission granted), to the
             phone over wireless debugging, connecting Termux's adb when it
             isn't (see adb_serial); without adb, pm install -r -g through
             rish (Shizuku).
             Never Android's installer, which calls Play Protect: with neither,
             the script stops;
  open       am start; with --termux, run-termux.sh on Termux:X11.

After them, in maestro's C++ (src/session.cpp), once a followed run went
well: each APK it signed copied to ready-apk/ (src/readyapk.cpp) and the
build's leftovers removed (src/buildcleanup.cpp). Before them, the build
dirs of the old layout moved into build/ (src/buildlayout.cpp).

With --rel-with-deb-info (-X) it builds a debuggable APK of its own
(com.rocha.owlview.reldebug, .relDbg from 2026-11-20 until OwlView; the debug
key, beside the app and --debuggable's) from the preset
android-relwithdebinfo: the C++ at -O2 with full debug info, in
build/build-relwithdebinfo/. CMakeLists.txt names its package for Gradle, whose
debug build type makes both debuggable APKs.

With --termux, --debuggable (-tD) and --rel-with-deb-info (-tX) pick
Termux:X11's Debug and RelWithDebInfo builds (presets termux-debug and
termux-reldbg); with --cloud (-tg, -tDg, -txg, -tXg) GitHub Actions builds
one of the four in termux-docker on an arm64 runner (build-termux.yml), and
its executable lands in build/build-termux[-<preset>]-cloud/, opened from
there.

With --all (-A) it makes every version, three apps side by side: the app,
--debuggable's and --rel-with-deb-info's, each signed with its key and
installed, none opened; with --cloud the three are built by GitHub Actions
at once (build-apk.yml's input variant: release, debug, relDbg). With
--termux, Termux's four builds, none opened (-tAg: the four from the cloud).

With --max-optimization it builds from the presets android-max or termux-max
(ThinLTO, -O3, tuned for the phone's cores) in build/build-max/ or
build/build-termux-max/, leaving the everyday build dir (build/build-no-op/)
and its compile database alone; the first such build compiles everything.

All of it runs in native Termux. Started in the Fedora container, it connects
adb there first (the port prompt needs this terminal; the connection, made on
the adb server both sides share, stays), then runs itself again through
`native`, which maps the current directory into the rootfs and passes the
arguments as they are.

On the Linux PC (common.on_pc(): no Termux, no `native`) it all runs there,
with the presets pc-*, without the battery check or the boost; on Windows
(common.on_windows()) it stops at once, since the presets pc-* are Linux's.

With --cloud the phone doesn't build: GitHub Actions does
(.github/workflows/build-apk.yml, preset android-ci), and this script, in the
container where gh is, waits for the run of GitHub's main, downloads its
unsigned APK into build/build-cloud/, then signs it on the phone with the release
key, installs and opens it.

Every run's whole output also goes to logs/buildApk-<preset>-<date>.log (the
newest 20 are kept). --verbose puts Gradle at info (each Maven download is
logged), with every deprecation and whole stack traces.

One class per file (2026-10-25, the user's "divide o código em classes por
arquivo"; one buildApk.py until that morning, then modules of functions):
- runner.py: main(), the entry (the root's buildApk.py finds the root and
  calls it);
- cli.py: CommandLine (the arguments, checked, and the target they name);
- front.py: Front (the terminal's part: pyright, gh, adb's prompt, then the
  worker, followed); worker.py: Worker (the run in native Termux);
  stop.py: RunStopper (Ctrl+C and -K: the worker's whole group);
- targets.py: Target (a preset, its build dir, APK and preset values);
  variant.py: Variant (the app or the debuggable APK beside it);
- boost.py: Boost (the `with` around the build; the boost itself is
  `maestro step boost`);
- gradle.py: Gradle (the Kotlin daemons and the Gradle clients; stopping
  the daemon is `maestro step gradle-stop`); signing the APK is `maestro
  step sign`, opening on Termux:X11 `maestro step x11`; cloud.py:
  CloudBuild (--cloud);
- runlog.py: RunLog (the run's log); tee.py: Tee; stamped.py: Stamped
  (every line starts with the hour and the run's time); linecolor.py:
  LineColor (the screen's colors: each line's time since the one before,
  and its kind); the build itself (clean, vcpkg, configure, the APK step
  and its logs) is C++: `maestro step target <preset>`;
- the phone is C++: `maestro step install` (adb), `battery`,
  `free-memory`;
- checks/: CheckOptions (what the command line asks; the checks are
  `maestro step lint` and `maestro step pyright`);
- common.py: what every class uses (Failure, running a command, the
  timed step, Termux's paths, the free memory), plain functions.
buildapk/build_elf.py compiles it all into buildApk-termux.

Usage: ./buildApk.py [-txcnrlbufpgCNasidkveDXAKTB] [-P PORT] [-j N] [-o TEXT]
[-L FILE]...
Every option has a letter, and the letters combine (-bxl); ./buildApk.py
--usage lists them with examples.
"""
