# File index

Generated from `git ls-files`. Regenerate after adding or removing files.
Rules and commands: `CLAUDE.md`; intent and decisions: `docs/design.md`.

## ./
The root: build files (CMake, presets, vcpkg), the rules for agents (CLAUDE.md) and the author's list (AutorTodo.md, first of all, and what of it is done, AutorDone.md), the agents' (Todo.md) and what they finished (done.md).

- `.clang-format`
- `.claude/settings.json`
- `.clangd`
- `.gitignore`
- `.mcp.json`
- `AutorDone.md`
- `AutorTodo.md`
- `CLAUDE.md`
- `CMakeLists.txt`
- `CMakePresets.json`
- `LICENSE`
- `build.py`
- `setup.py`
- `Todo.md`
- `done.md`
- `vcpkg-configuration.json`
- `vcpkg.json`

## .claude/skills/typescript/
The project skill for TypeScript: maestro's src/ts and the build of a TypeScript project (npm build, check, deploy).

- `.claude/skills/typescript/SKILL.md`

## .github/
The cloud: maestro.yml builds and tests maestro as a Linux program (preset fedora, clang 23) on Ubuntu arm64 and keeps its executable; maestro-x64.yml the same on x86_64; maestro-termux.yml builds Termux's maestro by the Android NDK (ndk-llvm.sh puts clang 23 in it, termux-elf.sh checks the executable); typescript.yml checks src/ts; llvm-apt.sh adds apt.llvm.org, apt-install.sh installs and caches the Ubuntu packages, prune-caches.sh keeps the caches small, vcpkg-commit is the phone's vcpkg.

- `.github/apt-install.sh`
- `.github/llvm-apt.sh`
- `.github/ndk-llvm.sh`
- `.github/prune-caches.sh`
- `.github/termux-elf.sh`
- `.github/vcpkg-commit`

## .github/apt/
The Ubuntu packages maestro.yml and maestro-x64.yml, and maestro-termux.yml, install (apt-install.sh).

- `.github/apt/maestro-termux.txt`
- `.github/apt/maestro.txt`

## .github/vcpkg-downloads/
A patch vcpkg's fmt needs, and why.

- `.github/vcpkg-downloads/README.md`
- `.github/vcpkg-downloads/fmt-backport-4813.patch`

## .github/workflows/
The workflows: maestro and maestro-x64 (the Linux builds and their .elf), maestro-termux (Termux's, by the NDK), typescript, and Claude's review and mentions.

- `.github/workflows/claude-code-review.yml`
- `.github/workflows/claude.yml`
- `.github/workflows/maestro-termux.yml`
- `.github/workflows/maestro-x64.yml`
- `.github/workflows/maestro.yml`
- `.github/workflows/typescript.yml`

## cmake/
CMake helpers: the folders of src/ as include directories (sourcedirs.cmake), the unity blocks (unity.cmake) and the proof that clang's thread-safety analysis acts (threadsafety.cmake).

- `cmake/sourcedirs.cmake`
- `cmake/threadsafety.cmake`
- `cmake/unity.cmake`

## docs/
Intent and decisions (design.md, in Portuguese), the LLVM 23 plan, and this index.

- `docs/design.md`
- `docs/file-index.md`
- `docs/llvm23-plano.md`

## docs/handoff/
Prompts left by cloud sessions for the local Claude Code; each goes with the commit that closes it.

- `docs/handoff/2026-12-05-maestro-mcp.md`
- `docs/handoff/2026-12-09-build-window-doxy.md`
- `docs/handoff/2026-12-22-shaders.md`
- `docs/handoff/llvm23-local.md`

## maestromcp/
The MCP server without the program (maestro-standalone, Python with uv): reads what maestro leaves on disk, builds maestro natively, follows maestro.yml.

- `maestromcp/README.md`
- `maestromcp/__init__.py`
- `maestromcp/cloud.py`
- `maestromcp/phone.py`
- `maestromcp/project.py`
- `maestromcp/repo.py`
- `maestromcp/rules.py`
- `maestromcp/selfbuild.py`
- `maestromcp/server.py`
- `maestromcp/server.py.lock`

## maestromcp/tests/
maestromcp's tests.

- `maestromcp/tests/__init__.py`
- `maestromcp/tests/smoke.py`
- `maestromcp/tests/test_cloud.py`
- `maestromcp/tests/test_project.py`
- `maestromcp/tests/test_rules.py`

## native/
`native`: runs a command in native Termux from the Fedora container (a window of the tmux session `ibh`), and `native --adb`. A CMake project of its own, with nothing from vcpkg, that the OwlView's `tools/termux/setup-termux.py` builds first; its logic is tested by `tests/test_native.cpp`.

- `native/CMakeLists.txt`
- `native/main.cpp`
- `native/native_run.cpp`
- `native/native_run.h`

## ports/owl/
The overlay port of owl-stl's owl package (JoaoRoch4/owl-stl), with its feature term: maestro's terminal colors and colored line come from its owl::term::print.

- `ports/owl/portfile.cmake`
- `ports/owl/vcpkg.json`

## scripts/
The hello3d MCP (`.mcp.json`): its command, the headless Chrome that photographs its page, its test client and the flow (hello3d.md).

- `scripts/hello3d-client.mjs`
- `scripts/hello3d-mcp.sh`
- `scripts/hello3d.md`
- `scripts/package-lock.json`
- `scripts/package.json`
- `scripts/view.mjs`

## src/
The C++ sources, one .h/.cpp pair per class, in folders by role (each folder an include directory, cmake/sourcedirs.cmake; header names unique across them). main.cpp has one Maestro and one call; PCH.h is the one external header; tls_align.cpp aligns Bionic's TLS.

- `src/PCH.h`
- `src/main.cpp`
- `src/tls_align.cpp`

## src/app/
The program: Maestro (main.cpp's instance), the command line (Commands, Options), the Session that runs the user's words, the Queries for other programs, the Reporter's refusals; maestro test (TestRun), maestro self (SelfBuild) and maestro mcp (McpServer); the build's window over a running worker (BuildWindow) and maestro doxy, maestro as the host of the project's Doxygen HTML (DoxyHost).

- `src/app/buildwindow.cpp`
- `src/app/buildwindow.h`
- `src/app/commands.cpp`
- `src/app/commands.h`
- `src/app/doxyhost.cpp`
- `src/app/doxyhost.h`
- `src/app/librarybuild.cpp`
- `src/app/librarybuild.h`
- `src/app/maestro.cpp`
- `src/app/maestro.h`
- `src/app/mcp.cpp`
- `src/app/mcp.h`
- `src/app/npmbuild.cpp`
- `src/app/npmbuild.h`
- `src/app/options.cpp`
- `src/app/options.h`
- `src/app/queries.cpp`
- `src/app/queries.h`
- `src/app/reporter.cpp`
- `src/app/reporter.h`
- `src/app/selfbuild.cpp`
- `src/app/selfbuild.h`
- `src/app/selfwindow.cpp`
- `src/app/selfwindow.h`
- `src/app/session.cpp`
- `src/app/session.h`
- `src/app/shaderbuild.cpp`
- `src/app/shaderbuild.h`
- `src/app/soundbuild.cpp`
- `src/app/soundbuild.h`
- `src/app/sourcetree.cpp`
- `src/app/sourcetree.h`
- `src/app/testrun.cpp`
- `src/app/testrun.h`

## src/checks/
The lint step (LintStep): the C++ checks (CppChecks: clangd --check, clang-tidy, clang-check --analyze) and clang's AST dump made readable (AstDump).

- `src/checks/astdump.cpp`
- `src/checks/astdump.h`
- `src/checks/cppchecks.cpp`
- `src/checks/cppchecks.h`
- `src/checks/lintstep.cpp`
- `src/checks/lintstep.h`

## src/core/
What everything uses: MaestroBase, clang's attributes (Mutex, MutexLock, MAESTRO_GUARDED_BY), the Runner every program goes through (SystemRunner; the tests' fake), the Host (phone or PC), the Settings, the jobs by free memory.

- `src/core/attributes.h`
- `src/core/host.cpp`
- `src/core/host.h`
- `src/core/jobs.cpp`
- `src/core/jobs.h`
- `src/core/maestrobase.h`
- `src/core/onlineclock.cpp`
- `src/core/onlineclock.h`
- `src/core/overloaded.h`
- `src/core/process.cpp`
- `src/core/process.h`
- `src/core/settings.cpp`
- `src/core/settings.h`

## src/phone/
The phone: Phone (Termux's adb over TLS, rish as the fallback, the port scan), the Boost (other apps frozen, high performance), the device steps (battery, install).

- `src/phone/boost.cpp`
- `src/phone/boost.h`
- `src/phone/devicesteps.cpp`
- `src/phone/devicesteps.h`
- `src/phone/freememory.cpp`
- `src/phone/freememory.h`
- `src/phone/logcopy.cpp`
- `src/phone/logcopy.h`
- `src/phone/phone.cpp`
- `src/phone/phone.h`

## src/project/
The project maestro builds: where it is (project), its CMakePresets.json (Presets), the targets and variants (Target), its packages (Packages), build/'s layout (BuildLayout) and its leftovers (BuildCleanup), the compiler a build dir was configured with (ConfiguredCompiler).

- `src/project/buildcleanup.cpp`
- `src/project/buildcleanup.h`
- `src/project/buildlayout.cpp`
- `src/project/buildlayout.h`
- `src/project/compiler.cpp`
- `src/project/compiler.h`
- `src/project/packages.cpp`
- `src/project/packages.h`
- `src/project/presets.cpp`
- `src/project/presets.h`
- `src/project/project.cpp`
- `src/project/project.h`
- `src/project/target.cpp`
- `src/project/target.h`

## src/run/
A build's run: the Front on the proot's terminal, the Worker launched natively, the run's log (RunLog), and the runs in logs/ (Runs: tail, stop).

- `src/run/front.cpp`
- `src/run/front.h`
- `src/run/runlog.cpp`
- `src/run/runlog.h`
- `src/run/runs.cpp`
- `src/run/runs.h`
- `src/run/worker.cpp`
- `src/run/worker.h`

## src/steps/
The build's steps, each a *Step run as `maestro step <name>`: vcpkg, CMake, Gradle, signing, the cloud, codeindex; the APK's output, ready-apk/, Kotlin's daemons.

- `src/steps/apkoutput.cpp`
- `src/steps/apkoutput.h`
- `src/steps/cloudstep.cpp`
- `src/steps/cloudstep.h`
- `src/steps/buildreasons.cpp`
- `src/steps/buildreasons.h`
- `src/steps/cmakestep.cpp`
- `src/steps/cmakestep.h`
- `src/steps/codeindexstep.cpp`
- `src/steps/codeindexstep.h`
- `src/steps/gradlestep.cpp`
- `src/steps/gradlestep.h`
- `src/steps/kotlindaemons.cpp`
- `src/steps/kotlindaemons.h`
- `src/steps/readyapk.cpp`
- `src/steps/readyapk.h`
- `src/steps/signstep.cpp`
- `src/steps/signstep.h`
- `src/steps/vcpkgstep.cpp`
- `src/steps/vcpkgstep.h`

## src/ts/
TypeScript that runs on Termux's Node, not in maestro (exit codes); dist/ is committed.

- `src/ts/exit.mts`
- `src/ts/exit.test.mts`
- `src/ts/package-lock.json`
- `src/ts/package.json`
- `src/ts/tsconfig.build.json`
- `src/ts/tsconfig.json`

## src/ts/dist/
tsc's output, which the phone runs.

- `src/ts/dist/exit.mjs`

## src/ui/
The terminal: the FTXUI menu and its model without a terminal (MenuModel), the TerminalUi (questions and spinner, each on a jthread), the run's view (BuildView) and its colors (LineColor, the Palette's data drawn by MessageLine on the terminal and by ScreenLook in FTXUI, in 24-bit color); the windows and tabs as Emacs keeps them (Shell, Page, ListPage, Modal, ScreenLayout, MainMenu and its pages) and the build's tab (BuildPage: Stop, Pause, Lock, Background).

- `src/ui/buildconfig.cpp`
- `src/ui/buildconfig.h`
- `src/ui/buildpage.cpp`
- `src/ui/buildpage.h`
- `src/ui/buildview.cpp`
- `src/ui/buildview.h`
- `src/ui/custombuild.cpp`
- `src/ui/custombuild.h`
- `src/ui/docscontrol.h`
- `src/ui/frameclock.cpp`
- `src/ui/frameclock.h`
- `src/ui/keys.cpp`
- `src/ui/keys.h`
- `src/ui/librarycontrol.h`
- `src/ui/linecolor.cpp`
- `src/ui/linecolor.h`
- `src/ui/listpage.cpp`
- `src/ui/listpage.h`
- `src/ui/mainmenu.cpp`
- `src/ui/mainmenu.h`
- `src/ui/menu.cpp`
- `src/ui/menu.h`
- `src/ui/menu_model.cpp`
- `src/ui/menu_model.h`
- `src/ui/messageline.cpp`
- `src/ui/messageline.h`
- `src/ui/modal.cpp`
- `src/ui/modal.h`
- `src/ui/optionspage.cpp`
- `src/ui/optionspage.h`
- `src/ui/page.cpp`
- `src/ui/page.h`
- `src/ui/palette.cpp`
- `src/ui/palette.h`
- `src/ui/projectspage.cpp`
- `src/ui/projectspage.h`
- `src/ui/screenlayout.cpp`
- `src/ui/screenlayout.h`
- `src/ui/screenlook.cpp`
- `src/ui/screenlook.h`
- `src/ui/scrollpage.cpp`
- `src/ui/scrollpage.h`
- `src/ui/shell.cpp`
- `src/ui/shell.h`
- `src/ui/snakegame.cpp`
- `src/ui/snakegame.h`
- `src/ui/snakepage.cpp`
- `src/ui/snakepage.h`
- `src/ui/ui.cpp`
- `src/ui/ui.h`
- `src/ui/welcomepage.cpp`
- `src/ui/welcomepage.h`

## tests/
Two programs: maestro_tests (Catch2, test_*.cpp, the logic) and maestro_gtests (GoogleTest + gmock, gtest_*.cpp, what runs programs against a fake Runner).

- `tests/gtest_boost.cpp`
- `tests/gtest_checks.cpp`
- `tests/gtest_cloudstep.cpp`
- `tests/gtest_buildreasons.cpp`
- `tests/gtest_cmakestep.cpp`
- `tests/gtest_codeindexstep.cpp`
- `tests/gtest_devicesteps.cpp`
- `tests/gtest_doxy.cpp`
- `tests/gtest_freememory.cpp`
- `tests/gtest_front.cpp`
- `tests/gtest_librarybuild.cpp`
- `tests/gtest_logcopy.cpp`
- `tests/gtest_mcp.cpp`
- `tests/gtest_npmbuild.cpp`
- `tests/gtest_phone.cpp`
- `tests/gtest_selfbuild.cpp`
- `tests/gtest_shaderbuild.cpp`
- `tests/gtest_soundbuild.cpp`
- `tests/gtest_signstep.cpp`
- `tests/gtest_testrun.cpp`
- `tests/gtest_vcpkgstep.cpp`
- `tests/gtest_worker.cpp`
- `tests/android_log.cpp`
- `tests/test_attributes.cpp`
- `tests/test_buildcleanup.cpp`
- `tests/test_buildlayout.cpp`
- `tests/test_buildguard.cpp`
- `tests/test_buildpage.cpp`
- `tests/test_buildview.cpp`
- `tests/test_frameclock.cpp`
- `tests/test_kotlindaemons.cpp`
- `tests/test_libraries.cpp`
- `tests/test_linecolor.cpp`
- `tests/test_mainmenu.cpp`
- `tests/test_menu.cpp`
- `tests/test_messageline.cpp`
- `tests/test_native.cpp`
- `tests/test_onlineclock.cpp`
- `tests/test_options.cpp`
- `tests/test_project.cpp`
- `tests/test_projects.cpp`
- `tests/test_runlog.cpp`
- `tests/test_runs.cpp`
- `tests/test_screenlook.cpp`
- `tests/test_sidemenu.cpp`
- `tests/test_snake.cpp`
- `tests/test_themes.cpp`
- `tests/test_ui.cpp`
- `tests/test_uiwalk.cpp`
- `tests/test_welcomepage.cpp`

## triplets/
vcpkg's arm64-termux triplet and its toolchain (byte for byte the phone's ~/vcpkg-triplets and OwlView's triplets/), and arm64-termux-ndk, the cloud's build of Termux's maestro.

- `triplets/arm64-termux-ndk.cmake`
- `triplets/arm64-termux.cmake`
- `triplets/termux-toolchain.cmake`

## vendor/
The hello3d MCP's third-party sources (README.md: from where, which commits, what changed).

- `vendor/README.md`
- `vendor/hello3dmcp-frontend/.gitignore`
- `vendor/hello3dmcp-frontend/README.md`
- `vendor/hello3dmcp-frontend/docs/3d-app-notes/camera-centric-coordinates.md`
- `vendor/hello3dmcp-frontend/docs/3d-app-notes/color-models-reference.md`
- `vendor/hello3dmcp-frontend/docs/setup-guides/netlify-setup.md`
- `vendor/hello3dmcp-frontend/hello3dmcp-frontend-hello3dllm.code-workspace`
- `vendor/hello3dmcp-frontend/index.html`
- `vendor/hello3dmcp-frontend/package-lock.json`
- `vendor/hello3dmcp-frontend/package.json`
- `vendor/hello3dmcp-frontend/public/models/gltf/LeePerrySmith/LeePerrySmith.glb`
- `vendor/hello3dmcp-frontend/public/vite.svg`
- `vendor/hello3dmcp-frontend/src/Application.js`
- `vendor/hello3dmcp-frontend/src/AreaLight.js`
- `vendor/hello3dmcp-frontend/src/CameraController.js`
- `vendor/hello3dmcp-frontend/src/InteractionModeManager.js`
- `vendor/hello3dmcp-frontend/src/Model.js`
- `vendor/hello3dmcp-frontend/src/RayPicker.js`
- `vendor/hello3dmcp-frontend/src/RotationController.js`
- `vendor/hello3dmcp-frontend/src/SceneManager.js`
- `vendor/hello3dmcp-frontend/src/WebSocketClient.js`
- `vendor/hello3dmcp-frontend/src/constants.js`
- `vendor/hello3dmcp-frontend/src/main.js`
- `vendor/hello3dmcp-frontend/src/style.scss`
- `vendor/hello3dmcp-frontend/src/utils/color/color.js`
- `vendor/hello3dmcp-frontend/src/utils/coordinates/CoordinateSystem.js`
- `vendor/hello3dmcp-frontend/vite.config.js`
- `vendor/hello3dmcp-server/.env`
- `vendor/hello3dmcp-server/.env.example`
- `vendor/hello3dmcp-server/.gitignore`
- `vendor/hello3dmcp-server/README.md`
- `vendor/hello3dmcp-server/build-mcpb.js`
- `vendor/hello3dmcp-server/docs/RAG-explanation.md`
- `vendor/hello3dmcp-server/docs/from-single-user-to-multi-user.md`
- `vendor/hello3dmcp-server/docs/high-level-command-language-notes.md`
- `vendor/hello3dmcp-server/docs/llm_api_audit.md`
- `vendor/hello3dmcp-server/docs/manifest-json-usage.md`
- `vendor/hello3dmcp-server/docs/mcp-inspector-screenshot.png`
- `vendor/hello3dmcp-server/docs/mcp-notes/bidirectional-communication-flow.md`
- `vendor/hello3dmcp-server/docs/mcp-notes/bidirectional-communication-testing.md`
- `vendor/hello3dmcp-server/docs/mcp-notes/claude-state-memory.md`
- `vendor/hello3dmcp-server/docs/mcp-notes/context-vs-query-decision.md`
- `vendor/hello3dmcp-server/docs/mcp-notes/mcp-server-deployment.md`
- `vendor/hello3dmcp-server/docs/mcp-notes/mcp-server-vs-web-server.md`
- `vendor/hello3dmcp-server/docs/mcp-notes/tool-routing-explanation.md`
- `vendor/hello3dmcp-server/docs/mcp-notes/toward-bidirectional-communication.md`
- `vendor/hello3dmcp-server/docs/mcp-package-implementation-plan.md`
- `vendor/hello3dmcp-server/docs/regarding-llm-aware-apps.md`
- `vendor/hello3dmcp-server/docs/setup-guides/chatgpt-setup.md`
- `vendor/hello3dmcp-server/docs/setup-guides/claude-desktop-setup.md`
- `vendor/hello3dmcp-server/docs/setup-guides/hosting-issues.md`
- `vendor/hello3dmcp-server/docs/setup-guides/netlify-setup.md`
- `vendor/hello3dmcp-server/docs/state-manipulation.md`
- `vendor/hello3dmcp-server/docs/version-sync-cheat-sheet.md`
- `vendor/hello3dmcp-server/docs/zod-schemas.md`
- `vendor/hello3dmcp-server/esbuild.config.js`
- `vendor/hello3dmcp-server/hello3d-mcp-server-with-hello3dllm.code-workspace`
- `vendor/hello3dmcp-server/hello3d-mcp-server-with-igvweb-mcp.code-workspace`
- `vendor/hello3dmcp-server/manifest.json`
- `vendor/hello3dmcp-server/package-lock.json`
- `vendor/hello3dmcp-server/package.json`
- `vendor/hello3dmcp-server/scripts/sync-version.js`
- `vendor/hello3dmcp-server/server.js`
- `vendor/hello3dmcp-server/src/utils/color/color.js`
