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

std::span<const SignStep::Tool> SignStep::tools() {
  // In a member function the class is complete, so the table can point to
  // its members.
  static constexpr auto kTools = std::to_array<Tool>({
      {"zipalign", &SignStep::align_command},
      {"apksigner", &SignStep::command},
      {"zipalign -c", &SignStep::check_command},
  });
  return kTools;
}

std::vector<std::string> SignStep::on_host(
    std::vector<std::string> tool) const {
  std::vector<std::string> argv;
  if (through_native_) argv.emplace_back("native");
  argv.emplace_back("env");
  if (!on_pc_)
    argv.push_back(std::format("PATH={}/bin:/system/bin", Host::kTermuxPrefix));
  std::ranges::move(tool, std::back_inserter(argv));
  return argv;
}

std::vector<std::string> SignStep::align_command() const {
  return on_host({"zipalign", "-P", std::to_string(kLibPageKb), "-f",
                  std::to_string(kEntryAlignBytes), target_.unsigned_apk(),
                  target_.aligned_apk()});
}

std::vector<std::string> SignStep::command() const {
  const Variant variant = target_.variant();
  // PKCS12: the key's password is the store's.
  return on_host({"apksigner", "sign", "--ks", variant.keystore(home_),
                  "--ks-key-alias", variant.key_alias(), "--ks-pass",
                  variant.keystore_pass(home_), "--alignment-preserved",
                  "--out", target_.signed_apk(), target_.aligned_apk()});
}

std::vector<std::string> SignStep::check_command() const {
  return on_host({"zipalign", "-c", "-P", std::to_string(kLibPageKb),
                  std::to_string(kEntryAlignBytes), target_.signed_apk()});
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
  for (const Tool& tool : tools()) {
    const auto code = runner_.stream(
        (this->*tool.argv)(),
        [&out](std::string_view line) { out << line << std::flush; });
    if (!code || *code != 0) {
      out << std::format("\nmaestro: {} failed{}\n", tool.name,
                         code ? "" : ": " + code.error())
          << std::flush;
      return false;
    }
  }
  const std::chrono::duration<double> took =
      std::chrono::steady_clock::now() - began;
  out << std::format("==> {}: {:.1f} s\n", name, took.count());
  // The signed APK has it all; the aligned one would only take the space.
  std::error_code unkept;
  fs::remove(root_ / target_.aligned_apk(), unkept);
  std::error_code error;
  const auto size = fs::file_size(root_ / target_.signed_apk(), error);
  const auto packages = read_packages(root_);
  out << std::format("APK: {} ({:.1f} MB{}, aligned {} KB/{})\n",
                     target_.signed_apk(),
                     error ? 0.0 : static_cast<double>(size) / 1e6,
                     packages ? ", " + variant.package(*packages) : "",
                     kLibPageKb, kEntryAlignBytes)
      << std::flush;
  return true;
}

}  // namespace maestro
