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
// --termux --cloud: the app for Termux:X11 built by build-termux.yml, its
// executable downloaded into the dir run-termux.sh opens; one per preset.
const Target kTermuxCloud{"termux",         "build/build-termux-cloud",
                          "GitHub Actions", false,
                          ".debug",         "release"};
const Target kTermuxCloudDebug{
    "termux-debug",   "build/build-termux-debug-cloud",
    "GitHub Actions", false,
    ".debug",         "debug"};
const Target kTermuxCloudMax{"termux-max",     "build/build-termux-max-cloud",
                             "GitHub Actions", false,
                             ".debug",         "max"};
const Target kTermuxCloudRelDebug{
    "termux-reldbg",  "build/build-termux-reldbg-cloud",
    "GitHub Actions", false,
    ".debug",         "relDbg"};

// for_here(): on the PC, an APK's preset is its pc-* twin, in the same dir.
Target for_here(Target target, bool on_pc) {
  if (on_pc && target.uses_gradle()) target.preset = "pc-" + target.preset;
  return target;
}

}  // namespace

std::string Variant::package(const Packages& packages) const {
  return debuggable ? packages.app + suffix : packages.app;
}

std::string Variant::activity(const Packages& packages) const {
  return std::format("{}/{}.PlayerActivity", package(packages),
                     packages.classes);
}

std::string Variant::signed_name() const {
  if (!debuggable) return "MediaPlayerApp-signed.apk";
  std::string_view name = suffix;
  if (name.starts_with('.')) name.remove_prefix(1);
  return std::format("MediaPlayerApp-{}-signed.apk", name);
}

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

std::string Target::signed_apk() const {
  return build_dir + "/android-build/" + variant().signed_name();
}

bool Target::uses_gradle() const { return parts.contains("Gradle"); }

Target target_for(const Options& options, bool on_pc) {
  const bool cloud = options.has("cloud");
  if (options.has("preview")) return kTermuxPreview;
  if (options.has("termux")) {
    if (options.has("debuggable")) {
      return cloud ? kTermuxCloudDebug : kTermuxDebug;
    }
    if (options.has("rel-with-deb-info")) {
      return cloud ? kTermuxCloudRelDebug : kTermuxRelDebug;
    }
    if (options.has("max-optimization")) {
      return cloud ? kTermuxCloudMax : kTermuxMax;
    }
    return cloud ? kTermuxCloud : kTermux;
  }
  if (cloud) {
    if (options.has("debuggable")) return kCloudDebug;
    return options.has("rel-with-deb-info") ? kCloudRelDebug : kCloud;
  }
  if (options.has("debuggable")) return for_here(kApkDebug, on_pc);
  if (options.has("rel-with-deb-info")) return for_here(kApkRelDebug, on_pc);
  return for_here(options.has("max-optimization") ? kApkMax : kApk, on_pc);
}

std::vector<Target> targets_for(const Options& options, bool on_pc) {
  if (!options.has("all")) return {target_for(options, on_pc)};
  if (options.has("termux")) {
    if (options.has("cloud")) {
      return {kTermuxCloud, kTermuxCloudDebug, kTermuxCloudMax,
              kTermuxCloudRelDebug};
    }
    return {kTermux, kTermuxDebug, kTermuxMax, kTermuxRelDebug};
  }
  if (options.has("cloud")) return {kCloud, kCloudDebug, kCloudRelDebug};
  // The app always at -x's optimization (the user's request of 2026-11-20:
  // the version kept on the phone is the fast one); --opt-off: the plain
  // preset, quicker to build.
  const Target& app = options.has("opt-off") ? kApk : kApkMax;
  return {for_here(app, on_pc), for_here(kApkDebug, on_pc),
          for_here(kApkRelDebug, on_pc)};
}

std::optional<Target> target_named(std::string_view preset, bool cloud) {
  if (cloud) {
    for (const Target& there : {kCloud, kCloudDebug, kCloudRelDebug}) {
      if (there.preset == preset) return there;
    }
  }
  for (const Target& here :
       {kApk, kApkMax, kApkDebug, kApkRelDebug, kTermux, kTermuxMax,
        kTermuxDebug, kTermuxRelDebug, kTermuxPreview}) {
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
       {kCloud, kCloudDebug, kCloudRelDebug, kTermuxCloud, kTermuxCloudDebug,
        kTermuxCloudMax, kTermuxCloudRelDebug}) {
    if (there.preset == preset && there.cloud == cloud) return there;
  }
  return std::nullopt;
}

}  // namespace maestro
