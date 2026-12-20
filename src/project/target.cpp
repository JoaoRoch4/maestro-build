// SPDX-License-Identifier: BSD-3-Clause

#include "target.h"

#include <PCH.h>

namespace maestro {

namespace {

// targets.py's presets, each in its build dir: all of them in build/ since
// 2026-12-03 (OwlView's CMakePresets.json binaryDir; the user: "crie uma
// pasta build onde todos os build-* ficam e muda o build comum para
// build-no-op"), the preset android's being build/build-no-op.
const Target kApk{"android", "build/build-no-op", "C++, QML, Gradle"};
const Target kApkMax{"android-max", "build/build-max", "C++, QML, Gradle"};
// -z: OwlView's speed-only build (the user, 2026-12-11), -O3 everywhere.
const Target kApkMaxxxl{"android-maxxxl", "build/build-maxxxl",
                        "C++, QML, Gradle"};
// The debuggable APK (-D): the C++ in Debug.
const Target kApkDebug{"android-debug", "build/build-debug",
                       "C++ (Debug), QML, Gradle", true};
// A debuggable APK with its C++ optimized and full debug info (-X):
// com.rocha.owlview.reldebug, a third app beside the other two.
const Target kApkRelDebug{
    "android-relwithdebinfo", "build/build-relwithdebinfo",
    "C++ (RelWithDebInfo), QML, Gradle", true, ".reldebug"};
const Target kTermux{"termux", "build/build-termux", "C++, QML"};
const Target kTermuxMax{"termux-max", "build/build-termux-max", "C++, QML"};
const Target kTermuxMaxxxl{"termux-maxxxl", "build/build-termux-maxxxl",
                           "C++, QML"};
// -tD and -tX: Termux:X11's Debug and RelWithDebInfo builds.
const Target kTermuxDebug{"termux-debug", "build/build-termux-debug",
                          "C++ (Debug), QML"};
const Target kTermuxRelDebug{"termux-reldbg", "build/build-termux-reldbg",
                             "C++ (RelWithDebInfo), QML"};
const Target kTermuxPreview{"termux-preview", "build/build-termux-preview",
                            "C++, QML"};
// --cloud: the APK GitHub Actions built (build-apk.yml), its artifact
// downloaded where unsigned_apk() looks; with -D, -X or --all the
// debuggable ones too, each from a run with the input variant.
const Target kCloud{"android-ci-max", "build/build-cloud",
                    "GitHub Actions", false,
                    ".debug",         "release"};
const Target kCloudDebug{"android-ci-debug", "build/build-cloud-debug",
                         "GitHub Actions",   true,
                         ".debug",           "debug"};
const Target kCloudRelDebug{"android-ci-relwithdebinfo",
                            "build/build-cloud-relwithdebinfo",
                            "GitHub Actions",
                            true,
                            ".reldebug",
                            "relDbg"};
// -gz: build-apk.yml's variant maxxxl, the app itself (release key), its
// artifact MediaPlayerApp-maxxxl (OwlView 0.0.78).
const Target kCloudMaxxxl{"android-ci-maxxxl",
                          "build/build-cloud-maxxxl",
                          "GitHub Actions",
                          false,
                          ".debug",
                          "maxxxl"};
// for_here(): on the PC, an APK's preset is its pc-* twin, in the same dir.
Target for_here(Target target, bool on_pc) {
  if (on_pc && target.uses_gradle()) target.preset = "pc-" + target.preset;
  return target;
}

// The build target_for() picks (CLAUDE.md's rule 11, the user, 2026-12-06:
// "sem esse monte de if else usa std variant e constexpr array"): the first
// row whose family and variant are both on, an empty name always on, so the
// last row always matches. --preview before --termux (check() sets --termux
// for it); the cloud's APK is always at -x's optimization; termux is built
// here only (check() refuses --termux --cloud since 2026-12-06).
struct Pick {
  std::string_view family;
  std::string_view variant;
  const Target* target;
};
constexpr auto kPicks = std::to_array<Pick>({
    {"preview", "", &kTermuxPreview},
    {"termux", "debuggable", &kTermuxDebug},
    {"termux", "rel-with-deb-info", &kTermuxRelDebug},
    {"termux", "max-optimization", &kTermuxMax},
    {"termux", "maxxxl", &kTermuxMaxxxl},
    {"termux", "", &kTermux},
    {"cloud", "debuggable", &kCloudDebug},
    {"cloud", "rel-with-deb-info", &kCloudRelDebug},
    {"cloud", "maxxxl", &kCloudMaxxxl},
    {"cloud", "", &kCloud},
    {"", "debuggable", &kApkDebug},
    {"", "rel-with-deb-info", &kApkRelDebug},
    {"", "max-optimization", &kApkMax},
    {"", "maxxxl", &kApkMaxxxl},
    {"", "", &kApk},
});

// --all's builds, by the first family on: Termux's four, the cloud's three
// APKs, or the three here, the app always at -x's optimization (the user's
// request of 2026-11-20: the version kept on the phone is the fast one) but
// with --opt-off at the plain preset, quicker to build.
constexpr auto kAllTermux = std::to_array<const Target*>(
    {&kTermux, &kTermuxDebug, &kTermuxMax, &kTermuxRelDebug});
constexpr auto kAllCloud =
    std::to_array<const Target*>({&kCloud, &kCloudDebug, &kCloudRelDebug});
constexpr auto kAllQuick =
    std::to_array<const Target*>({&kApk, &kApkDebug, &kApkRelDebug});
constexpr auto kAllHere =
    std::to_array<const Target*>({&kApkMax, &kApkDebug, &kApkRelDebug});
struct AllBuilds {
  std::string_view family;
  std::span<const Target* const> targets;
};
constexpr auto kAllBuilds = std::to_array<AllBuilds>({
    {"termux", kAllTermux},
    {"cloud", kAllCloud},
    {"opt-off", kAllQuick},
    {"", kAllHere},
});

// An option on, or none asked for (an empty name).
bool on_or_none(const Options& options, std::string_view name) {
  return name.empty() || options.has(name);
}

// The letters that queue builds, in --all's order: -x, -D, -X, with -z
// after -x. Two or more of them on make one build each (the user,
// 2026-12-06: "xXD funcionar com o maestro fazendo uma fila de builds em vez
// de recusar").
constexpr auto kQueuedVariants = std::to_array<std::string_view>(
    {"max-optimization", "maxxxl", "debuggable", "rel-with-deb-info"});

// The build of one variant, as kPicks reads it with that letter alone on:
// the first row whose family is on and whose variant is it or none (the
// cloud has no -x row: its APK is always at -x's).
Target variant_target(const Options& options, std::string_view variant,
                      bool on_pc) {
  const auto pick =
      std::ranges::find_if(kPicks, [&options, variant](const Pick& row) {
        return on_or_none(options, row.family) &&
               (row.variant.empty() || row.variant == variant);
      });
  return for_here(*pick->target, on_pc);
}

}  // namespace

std::string Variant::package(const Packages& packages) const {
  return debuggable ? packages.app + suffix : packages.app;
}

std::string Variant::activity(const Packages& packages) const {
  return std::format("{}/{}.PlayerActivity", package(packages),
                     packages.classes);
}

std::string Variant::apk_name(std::string_view stage) const {
  if (!debuggable) return std::format("MediaPlayerApp-{}.apk", stage);
  std::string_view name = suffix;
  if (name.starts_with('.')) name.remove_prefix(1);
  return std::format("MediaPlayerApp-{}-{}.apk", name, stage);
}

std::string Variant::aligned_name() const { return apk_name("aligned"); }

std::string Variant::signed_name() const { return apk_name("signed"); }

std::string Variant::keystore(std::string_view home) const {
  return std::format("{}/.android/{}.keystore", home,
                     debuggable ? "debug" : "release");
}

std::string Variant::key_alias() const {
  return debuggable ? "androiddebugkey" : "release";
}

std::string Variant::keystore_pass(std::string_view home) const {
  if (debuggable) return "pass:android";
  return std::format("file:{}/.android/release.pass", home);
}

std::string Target::unsigned_apk() const {
  const std::string outputs = build_dir + "/android-build/build/outputs/apk";
  return debuggable ? outputs + "/debug/android-build-debug.apk"
                    : outputs + "/release/android-build-release-unsigned.apk";
}

std::string Target::aligned_apk() const {
  return build_dir + "/android-build/" + variant().aligned_name();
}

std::string Target::signed_apk() const {
  return build_dir + "/android-build/" + variant().signed_name();
}

bool Target::uses_gradle() const { return parts.contains("Gradle"); }

Target target_for(const Options& options, bool on_pc) {
  const auto pick = std::ranges::find_if(kPicks, [&options](const Pick& row) {
    return on_or_none(options, row.family) && on_or_none(options, row.variant);
  });
  return for_here(*pick->target, on_pc);
}

std::vector<Target> targets_for(const Options& options, bool on_pc) {
  if (!options.has("all")) {
    if (!is_queue(options)) return {target_for(options, on_pc)};
    std::vector<Target> queue;
    for (std::string_view variant : kQueuedVariants) {
      if (options.has(variant)) {
        queue.push_back(variant_target(options, variant, on_pc));
      }
    }
    return queue;
  }
  const auto all =
      std::ranges::find_if(kAllBuilds, [&options](const AllBuilds& row) {
        return on_or_none(options, row.family);
      });
  // A loop, not `| std::ranges::to<std::vector>()`: clang 23 can't read
  // libstdc++ 14's forward_like there (maestro.yml 47670623254).
  std::vector<Target> targets;
  targets.reserve(all->targets.size());
  for (const Target* target : all->targets) {
    targets.push_back(for_here(*target, on_pc));
  }
  return targets;
}

bool is_queue(const Options& options) {
  return std::ranges::count_if(kQueuedVariants,
                               [&options](std::string_view variant) {
                                 return options.has(variant);
                               }) >= 2;
}

std::optional<Target> target_named(std::string_view preset, bool cloud) {
  if (cloud) {
    for (const Target& there :
         {kCloud, kCloudDebug, kCloudRelDebug, kCloudMaxxxl}) {
      if (there.preset == preset) return there;
    }
  }
  for (const Target& here :
       {kApk, kApkMax, kApkMaxxxl, kApkDebug, kApkRelDebug, kTermux, kTermuxMax,
        kTermuxMaxxxl, kTermuxDebug, kTermuxRelDebug, kTermuxPreview}) {
    if (here.preset == preset) return here;
    // On the PC an APK's preset is its pc-* twin, in the same dir.
    if (here.uses_gradle() && "pc-" + here.preset == preset) {
      return for_here(here, true);
    }
  }
  return std::nullopt;
}

std::optional<Target> cloud_target(std::string_view preset,
                                   std::string_view cloud) {
  for (const Target& there :
       {kCloud, kCloudDebug, kCloudRelDebug, kCloudMaxxxl}) {
    if (there.preset == preset && there.cloud == cloud) return there;
  }
  return std::nullopt;
}

}  // namespace maestro
