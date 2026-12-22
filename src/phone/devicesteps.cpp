// SPDX-License-Identifier: BSD-3-Clause

#include "devicesteps.h"

#include <PCH.h>

namespace maestro {

namespace {

// What termux-battery-status prints, the part read here.
struct BatteryStatus {
  double temperature = 0;
};

// The step's header, its body, and its time when it went well (common.py's
// step()).
template <typename Body>
bool step(std::ostream& out, std::string_view name, Body body) {
  out << std::format("\n==> {}\n", name) << std::flush;
  const auto began = std::chrono::steady_clock::now();
  const bool ok = body();
  if (ok) {
    const std::chrono::duration<double> took =
        std::chrono::steady_clock::now() - began;
    out << std::format("==> {}: {:.1f} s\n", name, took.count());
  }
  out << std::flush;
  return ok;
}

// argv's output on out as it comes; its exit code (127: it didn't start).
int shown(Runner& runner, const std::vector<std::string>& argv,
          std::ostream& out) {
  const auto code =
      runner.stream(argv, [&out](std::string_view line) { out << line; });
  if (!code) {
    out << std::format("({})\n", code.error());
    return 127;
  }
  return *code;
}

}  // namespace

Battery::Battery(Runner& runner, PhoneAccess access, std::ostream& out)
    : runner_(runner), access_(access), out_(out) {}

std::optional<double> Battery::celsius() {
  std::vector<std::string> argv = termux(access_, {"termux-battery-status"});
  argv.insert(argv.begin(), {"timeout", "30"});
  const auto status = runner_.capture(argv);
  if (status) {
    if (auto read = rfl::json::read<BatteryStatus>(status->out)) {
      return read->temperature;
    }
  }
  out_ << std::format(
      "(no battery temperature: termux-battery-status gave {})\n",
      status ? status->code : 127);
  return std::nullopt;
}

bool Battery::check(bool force) {
  const std::optional<double> hot = celsius();
  if (!hot) return true;
  out_ << std::format("Battery at {:.1f} °C\n", *hot) << std::flush;
  if (*hot >= kHotCelsius && !force) {
    out_ << std::format(
                "\nmaestro: the phone is at {:.1f} °C: let it cool down, or "
                "pass --force\n",
                *hot)
         << std::flush;
    return false;
  }
  return true;
}

TermuxX11::TermuxX11(Runner& runner, PhoneAccess access, std::ostream& out)
    : runner_(runner), access_(access), out_(out) {}

std::vector<std::string> TermuxX11::command(const std::string& build_dir,
                                            bool preview) const {
  std::vector<std::string> argv;
  if (access_.through_native) argv.emplace_back("native");
  for (std::string word :
       {std::string("env"), "MEDIAPLAYER_BUILD=" + build_dir, std::string("sh"),
        std::string(preview ? "qml-preview.sh" : "run-termux.sh")}) {
    argv.push_back(std::move(word));
  }
  return argv;
}

bool TermuxX11::open(const std::string& build_dir, bool preview) {
  return step(out_, "open on Termux:X11", [&] {
    if (shown(runner_, command(build_dir, preview), out_) == 0) return true;
    out_ << std::format("\nmaestro: {} failed (see the output above)\n",
                        preview ? "qml-preview.sh" : "run-termux.sh");
    return false;
  });
}

}  // namespace maestro
