// SPDX-License-Identifier: BSD-3-Clause

// The boost: the other apps frozen and the phone at high performance while
// building, and everything put back afterwards (boost.py, in C++).

#ifndef MAESTRO_BOOST_H
#define MAESTRO_BOOST_H

#include <PCH.h>

#include "maestrobase.h"
#include "phone.h"

namespace maestro {

/**
 * What a boost changed, kept in kStateFile until it is undone, so a run
 * that dies is undone by the next one. Its JSON is boost.py's.
 */
struct BoostState {
  std::string low_power;
  std::string high_performance_mode_on;
  std::vector<std::string> frozen;

  bool operator==(const BoostState&) const = default;
};

/**
 * While the build runs: battery saver off and ColorOS's high performance
 * mode on, the other apps force-stopped and suspended (pm suspend: they
 * can't start again meanwhile), cached processes killed. Neither lifts
 * thermal throttling (ColorOS caps the cores at 42 °C whatever the mode);
 * the gain is power and memory. With browsers_on (--browsers-on,
 * 2026-11-15) the browsers stay running, and YouTube and YouTube Music too
 * (2026-11-16).
 */
class Boost : public MaestroBase {
 public:
  /** In the project's folder. */
  static constexpr std::string_view kStateFile = ".buildApk-boost.json";
  /**
   * Never frozen (prefixes): Termux and what it needs, the security and
   * VPN apps, the app before OwlView, WebView, messages, mail and 2FA.
   */
  static const std::vector<std::string_view>& keep_prefixes();
  /** System apps worth freezing besides the user's own. */
  static constexpr std::array<std::string_view, 3> kHeavySystemApps = {
      "com.android.chrome", "com.google.android.youtube",
      "com.google.android.apps.youtube.music"};
  /** Frozen whenever installed, running or not: every Firefox. */
  static constexpr std::array<std::string_view, 4> kAlwaysFreeze = {
      "org.mozilla.firefox", "org.mozilla.firefox_beta", "org.mozilla.fenix",
      "org.mozilla.focus"};
  /** Kept running with --browsers-on besides the browsers. */
  static constexpr std::array<std::string_view, 2> kBrowsersOnAlso = {
      "com.google.android.youtube", "com.google.android.apps.youtube.music"};
  /** A web link no app claims for itself: only a browser opens it. */
  static constexpr std::string_view kAnySite = "https://example.com";

  /**
   * shell on the phone, the state file in root; own: prefixes kept besides
   * keep_prefixes() (the project's app, its debuggable ones too).
   * free_mb and cpu_cap: the free memory and the big cores' cap, to show
   * the boost working.
   */
  Boost(PhoneShell shell, std::filesystem::path root,
        std::vector<std::string> own, std::function<int()> free_mb,
        std::function<std::string()> cpu_cap, std::function<void(int)> sleep);

  /**
   * What a boost freezes: the user's apps that run, the heavy system ones
   * that run, and every Firefox installed, less what is kept; sorted.
   */
  static std::vector<std::string> to_freeze(
      const std::set<std::string>& running,
      const std::set<std::string>& third_party,
      const std::set<std::string>& kept, const std::vector<std::string>& own);
  /**
   * Which of packages open any web link, asked one package at a time in
   * one call (asked for all at once, Android answers with the default
   * browser alone).
   */
  static std::set<std::string> browsers(
      const PhoneShell& shell, const std::vector<std::string>& packages);
  /**
   * Kept besides keep_prefixes(): the home screen, the keyboard, and the
   * apps playing sound (a media session PLAYING, or audio focus held).
   */
  static std::set<std::string> kept_packages(const PhoneShell& shell);

  /** The step `boost`: an earlier run's undone first, then this one's. */
  void boost(bool browsers_on, std::ostream& out);
  /** The step `unboost`: this run's undone, if it boosted. */
  void unboost(std::ostream& out);
  /**
   * A boost a dead run left behind, undone (--unfreeze, and every boost
   * first); false when there was none.
   */
  bool restore_leftover(std::ostream& out);

 private:
  std::optional<BoostState> saved() const;
  void undo(const BoostState& state);

  PhoneShell shell_;
  std::filesystem::path root_;
  std::vector<std::string> own_;
  std::function<int()> free_mb_;
  std::function<std::string()> cpu_cap_;
  std::function<void(int)> sleep_;
};

/** The big cores' current frequency cap, "1804 MHz" (or "?"). */
std::string cpu_max_mhz(
    const std::filesystem::path& file =
        "/sys/devices/system/cpu/cpu7/cpufreq/scaling_max_freq");

}  // namespace maestro

#endif  // MAESTRO_BOOST_H
