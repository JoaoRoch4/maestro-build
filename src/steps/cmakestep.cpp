// SPDX-License-Identifier: BSD-3-Clause

#include "cmakestep.h"

#include <PCH.h>

#include "apkoutput.h"
#include "buildlayout.h"
#include "buildreasons.h"
#include "compiler.h"
#include "gradlestep.h"
#include "jobs.h"
#include "vcpkgstep.h"

namespace maestro {

namespace fs = std::filesystem;

namespace {

// The step's header and its time, as common.py's step() prints them; body
// says whether it went well (a failed step prints no end line).
template <typename Body>
bool step(std::ostream& out, std::string_view name, Body body) {
  out << std::format("\n==> {}\n", name) << std::flush;
  const auto began = std::chrono::steady_clock::now();
  const bool ok = body();
  if (ok) {
    const std::chrono::duration<double> took =
        std::chrono::steady_clock::now() - began;
    out << std::format("==> {}: {:.1f} s\n", name, took.count()) << std::flush;
  }
  return ok;
}

bool failed(std::ostream& out, std::string_view why) {
  out << std::format("\nmaestro: {}\n", why) << std::flush;
  return false;
}

// In the build dir, dated as the CMakePresets.json of its last good configure.
constexpr std::string_view kConfigureStamp = ".maestro-configured";

}  // namespace

CMakeStep::CMakeStep(Runner& runner, fs::path root, const Presets& presets,
                     Target target, bool on_pc, bool through_native,
                     fs::path gradle_home)
    : runner_(runner),
      root_(std::move(root)),
      presets_(presets),
      target_(std::move(target)),
      on_pc_(on_pc),
      through_native_(through_native),
      gradle_home_(std::move(gradle_home)) {}

std::vector<std::string> CMakeStep::native(
    std::vector<std::string> argv) const {
  if (through_native_) argv.insert(argv.begin(), "native");
  return argv;
}

std::optional<std::string> CMakeStep::cached(std::string_view name) const {
  std::ifstream in(root_ / target_.cache());
  const std::string prefix = std::string(name) + ":";
  for (std::string line; std::getline(in, line);) {
    if (!line.starts_with(prefix)) continue;
    const auto equals = line.find('=');
    if (equals != std::string::npos) return line.substr(equals + 1);
  }
  return std::nullopt;
}

std::optional<std::string> CMakeStep::toolchain_changed() const {
  const std::optional<std::string> old = cached("CMAKE_TOOLCHAIN_FILE");
  auto variables =
      presets_.cache_variables(target_.preset, Presets::process_env);
  std::string toolchain;
  if (variables) {
    if (const auto it = variables->find("CMAKE_TOOLCHAIN_FILE");
        it != variables->end()) {
      toolchain = it->second;
    }
  }
  if (!old || *old == toolchain) return std::nullopt;
  return std::format(
      "{}/ was configured with the toolchain {}, and the preset now has {}: "
      "CMake keeps the old one on an existing cache",
      target_.build_dir, *old, toolchain);
}

bool CMakeStep::libraries_moved() const {
  const std::optional<std::string> old = cached("VCPKG_INSTALLED_DIR");
  if (!old || !old->ends_with(std::format("{}/{}", target_.build_dir,
                                          VcpkgStep::kInstalled))) {
    return false;
  }
  const auto variables =
      presets_.cache_variables(target_.preset, Presets::process_env);
  if (!variables) return false;
  const auto now = variables->find("VCPKG_INSTALLED_DIR");
  return now != variables->end() && !now->second.empty();
}

void CMakeStep::unconfigure(std::ostream& out) const {
  out << std::format(
      "\n{}/ is configured again, once: its libraries moved out of it\n",
      target_.build_dir);
  for (const std::string_view name : BuildLayout::kConfigured) {
    std::error_code error;
    fs::remove_all(root_ / target_.build_dir / name, error);
  }
}

std::optional<std::string> CMakeStep::compiler_changed() const {
  // The OwlView on 2026-12-06: the NDK's clang++ went from ~/llvm-22 to
  // ~/llvm-23 behind the same path, ninja found nothing to do, and every -x
  // and -A failed on a PCH of clang 22 ("uses an older format that is no
  // longer supported") until a -c (the user: "por que -x e -A nao
  // funcuonam").
  const std::optional<ConfiguredCompiler> made =
      configured_compiler(root_ / target_.build_dir);
  if (!made || made->path.empty()) return std::nullopt;
  const auto answer = runner_.capture(native({made->path, "--version"}));
  if (!answer || !answer->ok()) return std::nullopt;
  const std::optional<std::string> now = clang_version(answer->out);
  if (!now || *now == made->version) return std::nullopt;
  return std::format(
      "{}/ was configured with clang {}, and {} is clang {} now: ninja "
      "doesn't see a compiler swapped behind the same path, and the new one "
      "can't read the old one's PCH",
      target_.build_dir, made->version, made->path, *now);
}

bool CMakeStep::clean(bool asked, std::ostream& out) {
  const fs::path folder = root_ / target_.build_dir;
  if (!asked) {
    const std::optional<std::string> why =
        toolchain_changed().or_else([this] { return compiler_changed(); });
    if (!why) return true;
    out << std::format("\n{}, so {}/ starts over\n", *why, target_.build_dir);
  }
  return step(out, "clean", [&] {
    std::error_code error;
    if (!fs::exists(folder, error)) return true;
    // Everything but unitybuild/: the unity blocks and their compile times
    // (cmake/unity_blocks.py), so the clean build packs the same blocks and
    // ccache finds them (the user, 2026-11-23: "guarda dentro da pasta de
    // build tipo build/build-max/unitybuild").
    for (fs::directory_iterator entry(folder, error), end;
         !error && entry != end; entry.increment(error)) {
      if (entry->path().filename() == kKeepOnClean) continue;
      std::error_code gone;
      fs::remove_all(entry->path(), gone);
      if (gone) {
        return failed(out, std::format("could not empty {}/: {}",
                                       target_.build_dir, gone.message()));
      }
    }
    return true;
  });
}

bool CMakeStep::configure(std::ostream& out) {
  std::error_code error;
  // The presets as the last good configure read them: the stamp has their
  // date. The cache's own date is not enough, since CMake leaves the file
  // alone when no value changed: after a preset's edit that changes none,
  // every build configured again (2026-12-22, the user: "mesmo que você não
  // tenha mexido em nada").
  const fs::path stamp = root_ / target_.build_dir / kConfigureStamp;
  const auto presets = fs::last_write_time(root_ / "CMakePresets.json", error);
  const bool known = !error;
  const auto stamped = fs::last_write_time(stamp, error);
  const bool same_presets = known && !error && stamped == presets;
  const fs::path cache = root_ / target_.cache();
  const fs::path ninja = root_ / target_.build_dir / "build.ninja";
  const auto configured = fs::last_write_time(cache, error);
  const bool fresh = !error && fs::exists(ninja, error) && known &&
                     (same_presets || configured >= presets);
  if (fresh) {
    out << std::format(
        "\n==> configure: {}/ is configured (ninja reruns CMake when a "
        "CMakeLists.txt or the vcpkg manifest changes)\n",
        target_.build_dir);
    return true;
  }
  return step(out, "configure", [&] {
    // A failed generate step leaves the cache without build.ninja (-D's
    // first configure, 2026-11-14), and ninja can't build from it.
    auto code = runner_.stream(
        native({"cmake", "--preset", target_.preset}),
        [&out](std::string_view line) { out << line << std::flush; });
    if (!code || *code != 0) {
      return failed(out,
                    std::format("cmake --preset {} failed", target_.preset));
    }
    if (known) {
      // Without a stamp the next build only configures again.
      std::error_code ignored;
      std::ofstream(stamp, std::ios::app).close();
      fs::last_write_time(stamp, presets, ignored);
    }
    return true;
  });
}

bool CMakeStep::build(int jobs, bool verbose, std::ostream& out) {
  out << std::format("\n({} compile jobs, {} MB free)\n", jobs, available_mb());
  const std::vector<std::string> command =
      native({"cmake", "--build", "--preset", target_.preset, "-j",
              std::to_string(jobs)});
  const auto began = std::chrono::system_clock::now();
  ApkOutput output(root_ / "logs", target_.preset, began, verbose);
  GradleStep gradle(runner_, root_, target_.build_dir, gradle_home_);
  std::vector<std::string> lines;
  const auto run_once = [&]() -> std::expected<int, std::string> {
    lines.clear();
    return runner_.stream(command, [&](std::string_view line) {
      lines.emplace_back(line);
      if (output.show(line)) out << line << std::flush;
    });
  };
  const bool ok = step(out, std::format("build ({})", target_.parts), [&] {
    auto code = run_once();
    if (code && *code != 0 &&
        std::ranges::any_of(lines, [](const std::string& line) {
          return line.contains("Pointer tag");
        })) {
      out << "\nld.lld hit Android's random 'Pointer tag' abort; building "
             "again\n"
          << std::flush;
      code = run_once();
    }
    const bool ran_apk = output.close();
    if (!code || *code != 0) {
      if (target_.uses_gradle() && ran_apk) {
        output.tail(out);
        gradle.daemon_tail(out);
      }
      return failed(
          out, code ? "the build failed (see the output above)" : code.error());
    }
    return true;
  });
  if (ok && target_.uses_gradle()) gradle.summary(out, lines, began, &output);
  return ok;
}

bool CMakeStep::zips(std::ostream& out) {
  // The project's targets (CMakeLists.txt), in the order the APK takes them.
  static constexpr auto kZipTargets =
      std::to_array<std::string_view>({"ytdlp_zipapp", "gallerydl_zip"});
  if (!configure(out)) return false;
  std::vector<std::string> args{"cmake", "--build", "--preset", target_.preset,
                                "--target"};
  for (const std::string_view name : kZipTargets) args.emplace_back(name);
  const std::vector<std::string> command = native(std::move(args));
  return step(out, "yt-dlp's and gallery-dl's zips (make)", [&] {
    const auto code = runner_.stream(
        command, [&out](std::string_view line) { out << line << std::flush; });
    if (!code || *code != 0) {
      return failed(
          out, code ? "the zips failed (see the output above)" : code.error());
    }
    return true;
  });
}

int CMakeStep::run(const BuildRequest& request, std::ostream& out) {
  const int free_jobs =
      build_jobs(on_pc_, available_mb(), std::thread::hardware_concurrency());
  if (!clean(request.clean, out)) return 1;
  VcpkgStep vcpkg(runner_, root_, presets_, /*on_phone=*/!on_pc_,
                  through_native_);
  if (vcpkg.run(target_.preset, Presets::process_env, free_jobs, out) != 0) {
    return 1;
  }
  if (libraries_moved()) unconfigure(out);
  if (!configure(out)) return 1;
  BuildReasons reasons(runner_, root_ / target_.build_dir, through_native_);
  reasons.before(out);
  GradleStep gradle(runner_, root_, target_.build_dir, gradle_home_);
  if (target_.uses_gradle()) gradle.report(out, request.verbose);
  const bool built =
      build(request.jobs.value_or(free_jobs), request.verbose, out);
  reasons.after(out);
  if (!built) return 1;
  if (request.verbose && target_.uses_gradle() &&
      !gradle.maven_tree(out, target_.preset)) {
    failed(out, "gradlew dependencies failed (see above)");
    return 1;
  }
  return 0;
}

}  // namespace maestro
