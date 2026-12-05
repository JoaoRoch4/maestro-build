// SPDX-License-Identifier: BSD-3-Clause

#include "boost.h"

#include <PCH.h>

namespace maestro {

namespace fs = std::filesystem;

namespace {

std::vector<std::string> lines_of(std::string_view text) {
  std::vector<std::string> lines;
  for (auto line : std::views::split(text, '\n')) {
    std::string_view view(line);
    if (view.ends_with('\r')) view.remove_suffix(1);
    lines.emplace_back(view);
  }
  return lines;
}

std::string trimmed(std::string_view text) {
  const auto first = text.find_first_not_of(" \t\r\n");
  if (first == std::string_view::npos) return {};
  const auto last = text.find_last_not_of(" \t\r\n");
  return std::string(text.substr(first, last - first + 1));
}

// The first word of text after marker, or empty.
std::string word_after(std::string_view text, std::string_view marker) {
  const auto at = text.find(marker);
  if (at == std::string_view::npos) return {};
  const std::string rest = trimmed(text.substr(at + marker.size()));
  return rest.substr(0, rest.find_first_of(" \t"));
}

std::string joined(const std::vector<std::string>& words,
                   std::string_view separator) {
  std::string all;
  for (const std::string& word : words) {
    if (!all.empty()) all += separator;
    all += word;
  }
  return all;
}

}  // namespace

const std::vector<std::string_view>& Boost::keep_prefixes() {
  static const std::vector<std::string_view> prefixes = {
      "com.termux", "io.github.swiftstagrime.termuxrunner",
      "com.maazm7d.termuxhub", "moe.shizuku.", "com.anthropic.",
      "ch.protonvpn.", "proton.android.", "com.x8bit.bitwarden",
      "call.blacklist.", "com.microsoft.windowsintune.",
      // The app before OwlView, still installed with the user's playlists.
      "com.example.qtmediaplayer",
      // Every app's WebView: suspending it breaks pages inside other apps.
      "com.google.android.webview", "com.android.webview",
      "com.google.android.trichromelibrary",
      // Messages must keep arriving during a build.
      "com.whatsapp", "org.telegram.", "org.thoughtcrime.securesms",
      // Mail: a force-stopped app gets no push until it is opened again.
      "com.microsoft.office.outlook", "com.google.android.gm", "ch.protonmail.",
      // 2FA codes may be needed meanwhile.
      "com.azure.authenticator", "com.google.android.apps.authenticator2"};
  return prefixes;
}

Boost::Boost(PhoneShell shell, fs::path root, std::vector<std::string> own,
             std::function<int()> free_mb, std::function<std::string()> cpu_cap,
             std::function<void(int)> sleep)
    : shell_(std::move(shell)),
      root_(std::move(root)),
      own_(std::move(own)),
      free_mb_(std::move(free_mb)),
      cpu_cap_(std::move(cpu_cap)),
      sleep_(std::move(sleep)) {}

std::vector<std::string> Boost::to_freeze(
    const std::set<std::string>& running,
    const std::set<std::string>& third_party, const std::set<std::string>& kept,
    const std::vector<std::string>& own) {
  const auto in = [](const auto& list, const std::string& package) {
    return std::ranges::find(list, package) != std::ranges::end(list);
  };
  const auto kept_prefix = [&](const std::string& package) {
    return std::ranges::any_of(keep_prefixes(),
                               [&](std::string_view prefix) {
                                 return package.starts_with(prefix);
                               }) ||
           std::ranges::any_of(own, [&](const std::string& prefix) {
             return package.starts_with(prefix);
           });
  };
  std::set<std::string> frozen;
  for (const std::string& package : running) {
    if (third_party.contains(package) || in(kHeavySystemApps, package)) {
      frozen.insert(package);
    }
  }
  for (const std::string& package : third_party) {
    if (in(kAlwaysFreeze, package)) frozen.insert(package);
  }
  std::vector<std::string> sorted;
  for (const std::string& package : frozen) {
    if (!kept.contains(package) && !kept_prefix(package)) {
      sorted.push_back(package);
    }
  }
  return sorted;  // A std::set's order.
}

std::set<std::string> Boost::browsers(
    const PhoneShell& shell, const std::vector<std::string>& packages) {
  if (packages.empty()) return {};
  std::vector<std::string> names = packages;
  std::ranges::sort(names);
  const std::string out = shell(std::format(
      "for p in {}; do cmd package query-activities --brief -a "
      "android.intent.action.VIEW -c android.intent.category.BROWSABLE -d {} "
      "$p | grep -q / && echo $p; done",
      joined(names, " "), kAnySite));
  std::set<std::string> found;
  for (const std::string& line : lines_of(out)) {
    const std::string package = trimmed(line);
    if (std::ranges::contains(packages, package)) found.insert(package);
  }
  return found;
}

std::set<std::string> Boost::kept_packages(const PhoneShell& shell) {
  std::set<std::string> kept;
  const std::vector<std::string> home = lines_of(trimmed(
      shell("cmd package resolve-activity --brief -a "
            "android.intent.action.MAIN -c android.intent.category.HOME")));
  if (!home.empty() && home.back().contains('/')) {
    kept.insert(home.back().substr(0, home.back().find('/')));
  }
  const std::string keyboard =
      trimmed(shell("settings get secure default_input_method"));
  if (keyboard.contains('/'))
    kept.insert(keyboard.substr(0, keyboard.find('/')));
  std::string package;
  for (const std::string& line : lines_of(shell("dumpsys media_session"))) {
    if (line.contains("package=")) {
      package = word_after(line, "package=");
    } else if (line.contains("state=PLAYING") && !package.empty()) {
      kept.insert(package);
    }
  }
  for (const std::string& line : lines_of(shell("dumpsys audio"))) {
    if (line.contains("-- pack: ") && line.contains("loss: none")) {
      kept.insert(word_after(line, "-- pack: "));
    }
  }
  return kept;
}

std::optional<BoostState> Boost::saved() const {
  std::ifstream in(root_ / kStateFile);
  if (!in) return std::nullopt;
  std::stringstream text;
  text << in.rdbuf();
  auto state = rfl::json::read<BoostState>(text.str());
  if (!state) return BoostState{};  // Unreadable: nothing to put back.
  return *state;
}

void Boost::undo(const BoostState& state) {
  for (const std::string& package : state.frozen) {
    shell_(std::format("pm unsuspend {}", package));
  }
  if (state.low_power == "1") shell_("cmd power set-mode 1");
  if (state.high_performance_mode_on == "0" ||
      state.high_performance_mode_on == "1") {
    shell_(std::format("settings put system high_performance_mode_on {}",
                       state.high_performance_mode_on));
  }
  std::error_code error;
  fs::remove(root_ / kStateFile, error);
}

bool Boost::restore_leftover(std::ostream& out) {
  const std::optional<BoostState> state = saved();
  if (!state) return false;
  out << std::format(
             "(undoing the boost of an earlier run: {} apps unfrozen)\n",
             state->frozen.size())
      << std::flush;
  undo(*state);
  return true;
}

void Boost::boost(bool browsers_on, std::ostream& out) {
  restore_leftover(out);
  out << "\n==> boost\n" << std::flush;
  const auto began = std::chrono::steady_clock::now();
  const int before_mb = free_mb_();
  const std::string before_cap = cpu_cap_();
  BoostState state;
  state.low_power = trimmed(shell_("settings get global low_power"));
  // ColorOS keeps it in the system table, not global.
  state.high_performance_mode_on =
      trimmed(shell_("settings get system high_performance_mode_on"));
  std::set<std::string> third_party;
  for (const std::string& line : lines_of(shell_("pm list packages -3"))) {
    if (line.starts_with("package:"))
      third_party.insert(trimmed(line.substr(8)));
  }
  std::set<std::string> running;
  const std::vector<std::string> processes = lines_of(shell_("ps -A -o NAME"));
  for (std::size_t i = 1; i < processes.size(); ++i) {
    const std::string name = trimmed(processes[i]);
    if (!name.empty()) running.insert(name.substr(0, name.find(':')));
  }
  std::set<std::string> kept = kept_packages(shell_);
  state.frozen = to_freeze(running, third_party, kept, own_);
  if (browsers_on) {
    std::set<std::string> spared = browsers(shell_, state.frozen);
    spared.insert(kBrowsersOnAlso.begin(), kBrowsersOnAlso.end());
    kept.insert(spared.begin(), spared.end());
    std::erase_if(state.frozen, [&](const std::string& package) {
      return spared.contains(package);
    });
  }
  // Written first: if this run dies, the next one undoes it.
  std::ofstream(root_ / kStateFile) << rfl::json::write(state);
  shell_(
      "cmd power set-mode 0; settings put system high_performance_mode_on 1");
  if (!state.frozen.empty()) {
    std::vector<std::string> commands;
    for (const std::string& package : state.frozen) {
      commands.push_back(
          std::format("am force-stop {0}; pm suspend {0} >/dev/null", package));
    }
    shell_(joined(commands, "; "));
  }
  shell_("am kill-all");
  sleep_(2);
  const std::vector<std::string> kept_list(kept.begin(), kept.end());
  out << std::format(
      "froze {} apps ({}); kept {}\n", state.frozen.size(),
      state.frozen.empty() ? "none" : joined(state.frozen, ", "),
      kept_list.empty() ? "nothing extra" : joined(kept_list, ", "));
  out << std::format("free memory {} -> {} MB; big cores' cap {} -> {}\n",
                     before_mb, free_mb_(), before_cap, cpu_cap_());
  const std::chrono::duration<double> took =
      std::chrono::steady_clock::now() - began;
  out << std::format("==> boost: {:.1f} s\n", took.count()) << std::flush;
}

void Boost::unboost(std::ostream& out) {
  const std::optional<BoostState> state = saved();
  if (!state) return;  // Nothing boosted.
  out << "\n==> unboost\n" << std::flush;
  const auto began = std::chrono::steady_clock::now();
  undo(*state);
  const std::chrono::duration<double> took =
      std::chrono::steady_clock::now() - began;
  out << std::format("==> unboost: {:.1f} s\n", took.count()) << std::flush;
}

std::string cpu_max_mhz(const fs::path& file) {
  std::ifstream in(file);
  long khz = 0;
  if (!(in >> khz)) return "?";
  return std::format("{} MHz", khz / 1000);
}

}  // namespace maestro
