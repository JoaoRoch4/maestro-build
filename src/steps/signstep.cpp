// SPDX-License-Identifier: BSD-3-Clause

#include "signstep.h"

#include <PCH.h>

#include "host.h"
#include "packages.h"

namespace maestro {

namespace fs = std::filesystem;

SignStep::SignStep(Runner& runner, fs::path root, Target target,
                   std::string home, bool on_pc, bool through_native)
    : runner_(runner),
      root_(std::move(root)),
      target_(std::move(target)),
      home_(std::move(home)),
      on_pc_(on_pc),
      through_native_(through_native) {}

std::vector<std::string> SignStep::missing() const {
  const Variant variant = target_.variant();
  std::vector<std::string> absent;
  for (std::string path :
       {variant.keystore(home_), variant.keystore_pass(home_)}) {
    if (path.starts_with("pass:")) continue;  // On the command line.
    if (path.starts_with("file:")) path.erase(0, 5);
    if (!fs::exists(path)) absent.push_back(std::move(path));
  }
  return absent;
}

std::vector<std::string> SignStep::command() const {
  const Variant variant = target_.variant();
  std::vector<std::string> argv;
  if (through_native_) argv.emplace_back("native");
  argv.emplace_back("env");
  if (!on_pc_)
    argv.push_back(std::format("PATH={}/bin:/system/bin", Host::kTermuxPrefix));
  // PKCS12: the key's password is the store's.
  for (std::string arg :
       {std::string("apksigner"), std::string("sign"), std::string("--ks"),
        variant.keystore(home_), std::string("--ks-key-alias"),
        variant.key_alias(), std::string("--ks-pass"),
        variant.keystore_pass(home_), std::string("--out"),
        target_.signed_apk(), target_.unsigned_apk()}) {
    argv.push_back(std::move(arg));
  }
  return argv;
}

bool SignStep::run(std::ostream& out) {
  const Variant variant = target_.variant();
  const std::string name = variant.debuggable ? "sign (debug key)" : "sign";
  out << std::format("\n==> {}\n", name) << std::flush;
  const auto began = std::chrono::steady_clock::now();
  if (const std::vector<std::string> absent = missing(); !absent.empty()) {
    std::string list;
    for (const std::string& path : absent) {
      list += (list.empty() ? "no " : " and no ") + path;
    }
    out << std::format(
               "\nmaestro: {} (see the project's CLAUDE.md, \"Release key\")\n",
               list)
        << std::flush;
    return false;
  }
  const auto code = runner_.stream(
      command(), [&out](std::string_view line) { out << line << std::flush; });
  if (!code || *code != 0) {
    out << std::format("\nmaestro: apksigner failed{}\n",
                       code ? "" : ": " + code.error())
        << std::flush;
    return false;
  }
  const std::chrono::duration<double> took =
      std::chrono::steady_clock::now() - began;
  out << std::format("==> {}: {:.1f} s\n", name, took.count());
  std::error_code error;
  const auto size = fs::file_size(root_ / target_.signed_apk(), error);
  const auto packages = read_packages(root_);
  out << std::format("APK: {} ({:.1f} MB{})\n", target_.signed_apk(),
                     error ? 0.0 : static_cast<double>(size) / 1e6,
                     packages ? ", " + variant.package(*packages) : "")
      << std::flush;
  return true;
}

}  // namespace maestro
