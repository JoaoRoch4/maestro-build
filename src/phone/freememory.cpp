// SPDX-License-Identifier: BSD-3-Clause

#include "freememory.h"

#include <PCH.h>

#include "boost.h"

namespace maestro {

namespace {

// The system's core (prefixes): never worth the risk.
constexpr auto kSystemCore = std::to_array<std::string_view>({
    "android.",
    "com.android.systemui",
    "com.android.launcher",
    "com.android.phone",
    "com.android.providers.",
    "com.android.bluetooth",
    "com.android.nfc",
    "com.android.se",
    "com.android.permissioncontroller",
    "com.google.android.gms",
    "com.google.android.gsf",
    "com.google.android.providers.",
    "com.google.android.ext.",
    "com.google.android.rkpdapp",
    "com.google.android.as",
    "com.google.android.inputmethod.",
    "com.google.android.permissioncontroller",
    "com.qti.",
    "com.qualcomm.",
    "org.codeaurora.",
    "vendor.",
    "com.oplus.gesture",
    "com.oplus.framework",
    "com.oplus.cosa",
    "com.oplus.battery",
    "com.oplus.athena",
});

// Mail (prefixes): killed in the background, never stopped.
constexpr auto kMail = std::to_array<std::string_view>({
    "com.microsoft.office.outlook",
    "com.google.android.gm",
    "ch.protonmail.",
});

// The seconds Android takes to give the memory back.
constexpr int kSettles = 2;

bool starts_with_any(const auto& prefixes, std::string_view package) {
  return std::ranges::any_of(prefixes, [package](std::string_view prefix) {
    return package.starts_with(prefix);
  });
}

// A package's name: letters, digits, _ and at least a dot inside.
bool is_package(std::string_view name) {
  return name.contains('.') && !name.starts_with('.') &&
         std::ranges::all_of(name, [](unsigned char letter) {
           return std::isalnum(letter) != 0 || letter == '.' || letter == '_';
         });
}

// command on each package, one after the other: a shell's line.
std::string each(std::string_view command,
                 const std::vector<std::string>& packages) {
  std::string line;
  for (const std::string& package : packages) {
    if (!line.empty()) line += "; ";
    line += std::format("{} {}", command, package);
  }
  return line;
}

std::string listed(const std::vector<std::string>& packages) {
  if (packages.empty()) return "none";
  std::string all;
  for (const std::string& package : packages) {
    if (!all.empty()) all += ", ";
    all += package;
  }
  return all;
}

}  // namespace

FreeMemory::FreeMemory(PhoneShell shell, std::vector<std::string> own,
                       std::function<int()> free_mb,
                       std::function<void(int)> sleep)
    : shell_(std::move(shell)),
      own_(std::move(own)),
      free_mb_(std::move(free_mb)),
      sleep_(std::move(sleep)) {}

FreeMemory::Plan FreeMemory::plan(const std::set<std::string>& running,
                                  const std::set<std::string>& third_party,
                                  const std::set<std::string>& kept,
                                  const std::vector<std::string>& own) {
  Plan plan;
  for (const std::string& package : running) {
    if (kept.contains(package) || starts_with_any(own, package) ||
        starts_with_any(kSystemCore, package)) {
      continue;
    }
    const bool mail = starts_with_any(kMail, package);
    if (!mail && starts_with_any(Boost::keep_prefixes(), package)) continue;
    const bool heavy = third_party.contains(package) ||
                       std::ranges::contains(Boost::kHeavySystemApps, package);
    (heavy && !mail ? plan.stopped : plan.killed).push_back(package);
  }
  return plan;  // Sorted: a std::set's order.
}

std::set<std::string> FreeMemory::app_processes(std::string_view ps) {
  std::set<std::string> packages;
  std::istringstream lines{std::string(ps)};
  std::string line;
  while (std::getline(lines, line)) {
    std::istringstream fields(line);
    std::string user;
    std::string name;
    if (!(fields >> user >> name) || !user.starts_with("u0_a")) continue;
    // "com.game:remote" is a process of com.game.
    name.resize(std::min(name.find(':'), name.size()));
    if (is_package(name)) packages.insert(std::move(name));
  }
  return packages;
}

void FreeMemory::run(bool browsers_on, std::ostream& out) {
  out << "\n==> free memory\n" << std::flush;
  const auto began = std::chrono::steady_clock::now();
  const int before = free_mb_();
  const std::set<std::string> running =
      app_processes(shell_("ps -A -o USER,NAME"));
  std::set<std::string> third_party;
  std::istringstream installed(shell_("pm list packages -3"));
  constexpr std::string_view kKey = "package:";
  for (std::string word; installed >> word;) {
    if (word.starts_with(kKey)) third_party.insert(word.substr(kKey.size()));
  }
  std::set<std::string> kept = Boost::kept_packages(shell_);
  if (browsers_on) {
    kept.insert(Boost::kAlwaysFreeze.begin(), Boost::kAlwaysFreeze.end());
    kept.insert(Boost::kHeavySystemApps.begin(), Boost::kHeavySystemApps.end());
  }
  const Plan going = plan(running, third_party, kept, own_);
  if (!going.stopped.empty()) shell_(each("am force-stop", going.stopped));
  if (!going.killed.empty()) shell_(each("am kill", going.killed));
  shell_("am kill-all");
  sleep_(kSettles);
  const int after = free_mb_();
  out << std::format("stopped: {}\n", listed(going.stopped));
  out << std::format("killed in the background: {} apps\n",
                     going.killed.size());
  out << std::format("free memory: {} -> {} MB ({:+d} MB)\n", before, after,
                     after - before);
  const std::chrono::duration<double> took =
      std::chrono::steady_clock::now() - began;
  out << std::format("==> free memory: {:.1f} s\n", took.count()) << std::flush;
}

}  // namespace maestro
