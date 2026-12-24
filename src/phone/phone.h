// SPDX-License-Identifier: BSD-3-Clause

// The phone as a run reaches it: Termux's adb over wireless debugging, rish
// (Shizuku) when adb is down, the notifications when neither answers, and
// installing, opening and following the app (py/steps/phone/, in C++).

#ifndef MAESTRO_PHONE_H
#define MAESTRO_PHONE_H

#include <PCH.h>

#include "maestrobase.h"
#include "process.h"
#include "settings.h"

namespace maestro {

/** Where maestro runs, as the phone's commands need it. */
struct PhoneAccess {
  bool on_pc = false;          /**< A PC: its own adb, no Termux. */
  bool through_native = false; /**< The container: Termux by `native`. */

  /** In Termux itself (neither the PC nor the container). */
  bool natively() const { return !on_pc && !through_native; }
  bool operator==(const PhoneAccess&) const = default;
};

/**
 * A command with Termux's PATH (common.py's termux()): through `native`
 * from the container, as is in Termux; on the PC through env all the same,
 * the PC's PATH.
 */
std::vector<std::string> termux(const PhoneAccess& access,
                                std::vector<std::string> argv);

/**
 * What a scan of the phone's own ports (127.0.0.1) found: every port that
 * took a connection, and those that answered adb's first packet as adbd
 * does (wireless debugging's). It needs neither Shizuku nor mDNS (the user,
 * 2026-12-05: "já detectar a porta sozinho").
 */
struct PortScan {
  std::vector<int> open; /**< Every port that took a connection. */
  std::vector<int> adbd; /**< Those that answered like adbd. */

  bool operator==(const PortScan&) const = default;
};

/**
 * The ports adbd listens on over wireless debugging: the kernel picks them
 * from Linux's ephemeral range (32768–60999 by default), so the scan covers
 * up to the last port.
 */
inline constexpr int kFirstAdbdPort = 32768;
inline constexpr int kLastAdbdPort = 65535;

/** adb's CNXN message ("host::"), the first thing a client sends adbd. */
[[nodiscard]] std::vector<std::byte> adb_connect_message();

/**
 * True when header (an adb message's first 24 bytes) is adbd's answer to
 * CNXN: STLS (wireless debugging's TLS), AUTH or CNXN, with its magic.
 */
[[nodiscard]] bool is_adbd_answer(std::span<const std::byte> header);

/**
 * Connects to every port of 127.0.0.1 from first to last, and sends those
 * that take it adb_connect_message(); a port is adbd's when its answer is
 * (is_adbd_answer).
 */
[[nodiscard]] PortScan scan_ports(int first, int last);

/** scan_ports() over kFirstAdbdPort to kLastAdbdPort. */
[[nodiscard]] PortScan scan_phone_ports();

/**
 * What the phone tells the user when it can't be reached: Termux:API's
 * notifications (never from the PC), and for adb a line and a voice.
 */
class Alerts : public MaestroBase {
 public:
  /** A tap on the notifications opens Developer options. */
  static constexpr std::string_view kDeveloperOptions =
      "am start -a android.settings.APPLICATION_DEVELOPMENT_SETTINGS";

  Alerts(Runner& runner, PhoneAccess access, std::ostream& out);

  /**
   * Neither adb nor Shizuku answers (the user asked to be told,
   * 2026-10-17): a notification whose id is adb-wifi's.
   */
  void no_access(std::string_view what);
  /**
   * adb is down, even when rish goes on in its place (2026-10-25): a line,
   * and on the phone a notification of its own (three buzzes, a red light)
   * and a voice. Once per Alerts.
   */
  void no_adb(std::string_view what);

 private:
  Runner& runner_;
  PhoneAccess access_;
  std::ostream& out_;
  bool adb_warned_ = false;
};

/** Termux's adb, connected to the phone over wireless debugging. */
class Adb : public MaestroBase {
 public:
  /** A Fedora adb server of its own, for mDNS only. */
  static constexpr std::string_view kMdnsPort = "5038";
  /**
   * On the PC: the phone on the home network, then over Tailscale
   * (~/CLAUDE.md, "Celular").
   */
  static constexpr std::array<std::string_view, 2> kPhoneHosts = {
      "192.168.1.3", "100.91.24.11"};

  /**
   * ask: the port the user types, after the question is shown; nullopt
   * when there is no terminal to ask on.
   */
  using Ask = std::function<std::optional<std::string>()>;
  /** The phone's ports, as scan_phone_ports() finds them. */
  using Scan = std::function<PortScan()>;

  /** How long Android keeps a pairing unused (Android 11 and later). */
  static constexpr std::int64_t kPairingLapse = 7 * 24 * 3600;

  /**
   * memory: maestro's config file (Config::adb), where the port that
   * answered and when are kept between runs; empty, nothing is kept.
   */
  Adb(Runner& runner, PhoneAccess access, Alerts& alerts, std::ostream& out,
      Ask ask, Scan scan = scan_phone_ports, std::filesystem::path memory = {});

  /** An adb command for the phone, run with Termux's adb. */
  std::vector<std::string> command(const std::string& serial,
                                   std::vector<std::string> args) const;
  /** The serials the local adb server has online. */
  std::vector<std::string> connected();
  /**
   * `native --adb [port]` (on the PC, `adb connect` to kPhoneHosts):
   * Termux's adb connected; its serial, or nullopt.
   */
  [[nodiscard]] std::optional<std::string> connect(
      const std::string& port = {});
  /**
   * Wireless debugging ports announced over mDNS, asked of an adb server
   * of its own on kMdnsPort (the one on 5037 may be Termux's, without
   * mDNS). Never natively: adb is Termux's there.
   */
  std::vector<std::string> mdns_ports();
  /**
   * The phone's serial, connecting adb when it isn't: the port given, the
   * one remembered (memory), the ports where adbd answers (scan; not on the
   * PC), an existing connection or the one rish finds (`native --adb`),
   * mDNS, and with prompt the port the user reads in Developer options
   * (opened on the phone). The port that connects is remembered. Wireless
   * debugging is never switched on from here: that restarts adbd and drops
   * Shizuku.
   */
  [[nodiscard]] std::optional<std::string> serial(const std::string& port,
                                                  bool prompt);
  /**
   * `maestro pair <code> [port]`: pairs Termux's adb with the phone, with
   * the code and the port of Developer options > Wireless debugging > Pair
   * device with pairing code. Without port, every open port that isn't
   * adbd's is tried (scan). The phone keeps the key, so it is done once;
   * then adb connects (serial()) and the port is remembered.
   */
  [[nodiscard]] bool pair(const std::string& code, const std::string& port);

 private:
  [[nodiscard]] std::optional<std::string> connect_from_pc(
      const std::string& port);
  /** What memory holds; the defaults without one. */
  AdbMemory recalled() const;
  /** Keeps serial's port (else port, the one connected on) and now. */
  void remember(const std::string& serial, const std::string& port);

  Runner& runner_;
  PhoneAccess access_;
  Alerts& alerts_;
  std::ostream& out_;
  Ask ask_;
  Scan scan_;
  std::filesystem::path memory_;
};

/** Shizuku's shell (uid 2000), the way in when adb is down. */
class Rish : public MaestroBase {
 public:
  explicit Rish(Runner& runner) : runner_(runner) {}
  /** Whether rish is here and Shizuku answers. */
  bool works();
  /**
   * A shell command through rish; what it printed (rish exits 0 and drops
   * the remote stderr whatever happened).
   */
  std::string run(const std::string& command);

 private:
  Runner& runner_;
};

/**
 * The phone through adb (a serial) or, without one, rish; the package and
 * the activity are the run's variant's.
 */
class Phone : public MaestroBase {
 public:
  /**
   * What adb and pm print for an APK signed with another key than the
   * installed app's.
   */
  static constexpr std::string_view kOtherKey =
      "INSTALL_FAILED_UPDATE_INCOMPATIBLE";
  /** In Download, so that rish's shell can read it. */
  static constexpr std::string_view kSharedApk =
      "/storage/emulated/0/Download/_qtmediaplayer.apk";
  /** The system's chatter left out of the app's log. */
  static constexpr std::array<std::string_view, 7> kNoise = {
      "Oplus",        "BufferQueue", "BufferPool",      "VRI[",
      "ViewRootImpl", "HWUI",        "ResourcesManager"};

  /**
   * The permissions Android keeps as app ops: switched on one by one in its
   * Settings, or by the shell's appops.
   */
  static constexpr auto kSpecialAccess = std::to_array<std::string_view>(
      {"MANAGE_EXTERNAL_STORAGE", "MANAGE_MEDIA", "WRITE_SETTINGS"});

  Phone(Runner& runner, PhoneAccess access, const Adb& adb,
        std::optional<std::string> serial, std::string package,
        std::string activity, std::ostream& out);

  /**
   * adb install -r -g (then the package's version and update time), or pm
   * install -r -g as the shell user through rish. -g grants the runtime
   * permissions (2026-11-16), grant_special_access() the rest. Never uninstalls
   * an app signed with another key: that loses the playlists, positions and
   * settings. False when it failed, said why.
   */
  bool install(const std::filesystem::path& apk);
  /** Starts the app; true when it started. */
  bool open();
  /**
   * The app's logcat, minus kNoise, until Ctrl+C. False when there is no
   * adb or the app isn't running.
   */
  bool follow_log();

 private:
  /**
   * Switches on the app's kSpecialAccess, which -g doesn't touch (the user,
   * 2026-12-24, asked whether maestro should after each install: "Sim"):
   * only what the APK asks for, by dumpsys package's text. Says what is on
   * and what Android refused; the install stands either way.
   */
  void grant_special_access(std::string_view package_dump);
  bool other_key(const std::vector<std::string>& lines);
  std::pair<int, std::vector<std::string>> stream(
      const std::vector<std::string>& argv);

  Runner& runner_;
  PhoneAccess access_;
  const Adb& adb_;
  std::optional<std::string> serial_;
  std::string package_;
  std::string activity_;
  std::ostream& out_;
};

/** A shell command run on the phone as the shell user; what it printed. */
using PhoneShell = std::function<std::string(const std::string&)>;

/**
 * The phone's shell for the boost (device.py's Phone.shell()): adb when
 * connected, else rish, saying adb is down; nullopt with neither. The
 * shell keeps runner, adb and its serial: it lives no longer than they.
 */
std::optional<PhoneShell> phone_shell(Runner& runner, Adb& adb, Alerts& alerts);

/** What `maestro step install` is asked, after the APK is signed. */
struct InstallRequest {
  std::string port;   /**< --port: wireless debugging's, if given. */
  bool prompt = true; /**< Ask the port when nothing else finds it. */
  bool open = false;  /**< Start the app once installed. */
  bool log = false;   /**< Then follow its log. */
  /**
   * --connect-only: adb connected (the prompt on this terminal), nothing
   * installed: the front, before the worker, which has no terminal.
   */
  bool connect_only = false;
  /** --log-only: the app's log, nothing installed (the front's --log). */
  bool log_only = false;

  bool operator==(const InstallRequest&) const = default;
};

/**
 * worker.py's install_and_open() after sign: adb (or rish, when adb is
 * down), install, open, the log. Never Android's installer, which calls
 * Play Protect.
 */
class InstallStep : public MaestroBase {
 public:
  /** scan and memory: Adb's (its constructor). */
  InstallStep(Runner& runner, PhoneAccess access, std::ostream& out,
              Adb::Ask ask, Adb::Scan scan = scan_phone_ports,
              std::filesystem::path memory = {});
  /** apk as package (its activity to open); false at the first failure. */
  bool run(const std::filesystem::path& apk, const std::string& package,
           const std::string& activity, const InstallRequest& request);

 private:
  Runner& runner_;
  PhoneAccess access_;
  std::ostream& out_;
  Alerts alerts_;
  Adb adb_;
};

}  // namespace maestro

#endif  // MAESTRO_PHONE_H
