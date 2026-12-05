// SPDX-License-Identifier: BSD-3-Clause

#include "phone.h"

#include <PCH.h>

#include "host.h"

namespace maestro {

namespace fs = std::filesystem;

namespace {

// Runs argv quietly for at most seconds (coreutils' timeout, here, in Termux
// and on the PC; common.py's capture(timeout=)): its code and output, code
// 127 when it couldn't start.
Captured quiet(Runner& runner, int seconds, std::vector<std::string> argv) {
  argv.insert(argv.begin(), {"timeout", std::to_string(seconds)});
  auto captured = runner.capture(argv);
  return captured ? *captured : Captured{127, captured.error()};
}

std::vector<std::string> lines_of(std::string_view text) {
  std::vector<std::string> lines;
  for (auto line : std::views::split(text, '\n')) {
    lines.emplace_back(std::string_view(line));
  }
  return lines;
}

std::string trimmed(std::string_view text) {
  const auto first = text.find_first_not_of(" \t\r\n");
  if (first == std::string_view::npos) return {};
  const auto last = text.find_last_not_of(" \t\r\n");
  return std::string(text.substr(first, last - first + 1));
}

}  // namespace

std::vector<std::string> termux(const PhoneAccess& access,
                                std::vector<std::string> argv) {
  std::vector<std::string> head;
  if (access.through_native) head.emplace_back("native");
  head.emplace_back("env");
  if (!access.on_pc) {
    head.push_back(std::format("PATH={}/bin:/system/bin", Host::kTermuxPrefix));
  }
  head.insert(head.end(), std::make_move_iterator(argv.begin()),
              std::make_move_iterator(argv.end()));
  return head;
}

Alerts::Alerts(Runner& runner, PhoneAccess access, std::ostream& out)
    : runner_(runner), access_(access), out_(out) {}

void Alerts::no_access(std::string_view what) {
  if (access_.on_pc) return;  // Termux:API is the phone's.
  quiet(runner_, 30,
        termux(access_,
               {"termux-notification", "--id", "adb-wifi", "--priority", "high",
                "--title", "maestro: sem Shizuku nem depuração sem fio",
                "--content",
                std::format("{} Ligue o Shizuku ou a depuração sem fio. Toque "
                            "para abrir as Opções do desenvolvedor.",
                            what),
                "--action", std::string(kDeveloperOptions)}));
}

void Alerts::no_adb(std::string_view what) {
  if (adb_warned_) return;
  adb_warned_ = true;
  if (access_.on_pc) {
    out_ << std::format(
                "\n(adb is down: {}. Wireless debugging off, or its port "
                "changed? -P PORT connects again)\n",
                what)
         << std::flush;
    return;
  }
  out_ << std::format(
              "\n(adb is down: {}. Wireless debugging off, or its port "
              "changed? `native --adb` connects again)\n",
              what)
       << std::flush;
  quiet(runner_, 30,
        termux(access_,
               {"termux-notification", "--id", "buildapk-adb", "--priority",
                "max", "--vibrate", "300,150,300,150,300", "--led-color",
                "ff0000", "--title", "⚠ maestro: o adb caiu", "--content",
                "A depuração sem fio não responde. Toque para abrir as Opções "
                "do desenvolvedor; depois `native --adb` conecta de novo.",
                "--action", std::string(kDeveloperOptions)}));
  quiet(runner_, 30,
        termux(access_, {"termux-tts-speak", "-l", "pt", "-n", "BR",
                         "Atenção: o adb caiu."}));
}

Adb::Adb(Runner& runner, PhoneAccess access, Alerts& alerts, std::ostream& out,
         Ask ask)
    : runner_(runner),
      access_(access),
      alerts_(alerts),
      out_(out),
      ask_(std::move(ask)) {}

std::vector<std::string> Adb::command(const std::string& serial,
                                      std::vector<std::string> args) const {
  args.insert(args.begin(), {"adb", "-s", serial});
  return termux(access_, std::move(args));
}

std::vector<std::string> Adb::connected() {
  const Captured devices = quiet(runner_, 30, {"adb", "devices"});
  std::vector<std::string> online;
  const std::vector<std::string> lines = lines_of(devices.out);
  for (std::size_t i = 1; i < lines.size(); ++i) {
    const std::string line = trimmed(lines[i]);
    if (line.ends_with("\tdevice"))
      online.push_back(line.substr(0, line.find('\t')));
  }
  return online;
}

std::optional<std::string> Adb::connect_from_pc(const std::string& port) {
  if (port.empty()) {
    const std::vector<std::string> online = connected();
    if (online.empty()) return std::nullopt;
    return online.front();
  }
  for (const std::string_view host : kPhoneHosts) {
    const std::string serial = std::format("{}:{}", host, port);
    quiet(runner_, 20, {"adb", "connect", serial});
    if (std::ranges::contains(connected(), serial)) return serial;
  }
  return std::nullopt;
}

std::optional<std::string> Adb::connect(const std::string& port) {
  if (access_.on_pc) return connect_from_pc(port);
  // `native --adb` is native-run's own (also natively), not a command.
  std::vector<std::string> argv = {"native", "--adb"};
  if (!port.empty()) argv.push_back(port);
  const Captured found = quiet(runner_, 60, argv);
  if (!found.ok()) return std::nullopt;
  std::string last;
  for (const std::string& line : lines_of(found.out)) {
    if (!trimmed(line).empty()) last = trimmed(line);
  }
  if (last.empty()) return std::nullopt;
  return last;
}

std::vector<std::string> Adb::mdns_ports() {
  if (access_.natively()) return {};  // Natively, adb is Termux's.
  std::vector<std::string> ports;
  const std::string server(kMdnsPort);
  for (int attempt = 0; attempt < 6 && ports.empty(); ++attempt) {
    // Discovery takes a moment after the server starts.
    if (attempt > 0) runner_.sleep(1);
    const Captured services =
        quiet(runner_, 15, {"adb", "-P", server, "mdns", "services"});
    if (services.code == 127) break;  // No adb here.
    for (const std::string& line : lines_of(services.out)) {
      if (!line.contains("_adb-tls-connect._tcp")) continue;
      const std::string address =
          trimmed(line.substr(line.find_last_of(" \t") + 1));
      ports.push_back(address.substr(address.rfind(':') + 1));
    }
  }
  quiet(runner_, 15, {"adb", "-P", server, "kill-server"});
  return ports;
}

std::optional<std::string> Adb::serial(const std::string& port, bool prompt) {
  if (!port.empty()) {
    if (auto serial = connect(port)) return serial;
    out_ << std::format("(could not connect on port {})\n", port);
  }
  if (auto serial = connect()) return serial;
  for (const std::string& found : mdns_ports()) {
    out_ << std::format("(wireless debugging announced over mDNS on port {})\n",
                        found);
    if (auto serial = connect(found)) return serial;
  }
  // Not in the native re-run: its stdin is a tmux pane nobody types in.
  if (prompt && ask_) {
    // Termux's am: the phone's own screen.
    if (!access_.on_pc) {
      std::vector<std::string> open;
      for (auto word : std::views::split(Alerts::kDeveloperOptions, ' ')) {
        open.emplace_back(std::string_view(word));
      }
      quiet(runner_, 60, termux(access_, open));
    }
    out_ << "Wireless debugging port (Developer options > Wireless debugging "
            "on the phone; Enter to skip):\n"
         << std::flush;
    if (const std::optional<std::string> typed = ask_()) {
      if (const std::string port_typed = trimmed(*typed); !port_typed.empty()) {
        if (auto serial = connect(port_typed)) return serial;
      }
    }
  }
  alerts_.no_adb("can't install or follow the app's log through it");
  return std::nullopt;
}

bool Rish::works() { return quiet(runner_, 20, {"rish", "-c", "true"}).ok(); }

std::string Rish::run(const std::string& command) {
  return quiet(runner_, 120, {"rish", "-c", command}).out;
}

Phone::Phone(Runner& runner, PhoneAccess access, const Adb& adb,
             std::optional<std::string> serial, std::string package,
             std::string activity, std::ostream& out)
    : runner_(runner),
      access_(access),
      adb_(adb),
      serial_(std::move(serial)),
      package_(std::move(package)),
      activity_(std::move(activity)),
      out_(out) {}

std::pair<int, std::vector<std::string>> Phone::stream(
    const std::vector<std::string>& argv) {
  std::vector<std::string> lines;
  const auto code = runner_.stream(argv, [&](std::string_view line) {
    lines.emplace_back(line);
    out_ << line << std::flush;
  });
  if (!code) {
    out_ << std::format("({})\n", code.error());
    return {127, lines};
  }
  return {*code, lines};
}

bool Phone::other_key(const std::vector<std::string>& lines) {
  if (std::ranges::none_of(lines, [](const std::string& line) {
        return line.contains(kOtherKey);
      })) {
    return false;
  }
  out_ << std::format(
              "\nmaestro: the installed {0} is signed with another key (the "
              "debug key before 2026-10-25?); it updates only once "
              "uninstalled, which loses its data: adb uninstall {0}, then "
              "run this again\n",
              package_)
       << std::flush;
  return true;
}

bool Phone::install(const fs::path& apk) {
  const auto began = std::chrono::steady_clock::now();
  const std::string name = serial_ ? std::format("install (adb, {})", *serial_)
                                   : std::string("install (rish, pm install)");
  out_ << std::format("\n==> {}\n", name) << std::flush;
  int code = 0;
  std::vector<std::string> lines;
  if (serial_) {
    std::tie(code, lines) =
        stream(adb_.command(*serial_, {"install", "-r", "-g", apk.string()}));
  } else {
    std::error_code error;
    fs::copy_file(apk, kSharedApk, fs::copy_options::overwrite_existing, error);
    if (error) {
      out_ << std::format("\nmaestro: can't copy the APK to {}: {}\n",
                          kSharedApk, error.message());
      return false;
    }
    const std::string tmp = std::format(
        "/data/local/tmp/{}", fs::path(kSharedApk).filename().string());
    std::tie(code, lines) =
        stream({"rish", "-c",
                std::format("cp {0} {1} && rm {0} && pm install -r -g {1}; "
                            "status=$?; rm -f {1}; exit $status",
                            kSharedApk, tmp)});
  }
  // rish exits 0 whatever happened: the key's line says it.
  if (other_key(lines)) return false;
  if (code != 0) {
    out_ << std::format("\nmaestro: {} install failed\n",
                        serial_ ? "adb" : "pm")
         << std::flush;
    return false;
  }
  const std::chrono::duration<double> took =
      std::chrono::steady_clock::now() - began;
  out_ << std::format("==> {}: {:.1f} s\n", name, took.count());
  if (serial_) {
    const Captured dumpsys = quiet(
        runner_, 60,
        adb_.command(*serial_, {"shell", "dumpsys", "package", package_}));
    for (const std::string& line : lines_of(dumpsys.out)) {
      if (line.contains("lastUpdateTime") || line.contains("versionName")) {
        out_ << trimmed(line) << '\n';
      }
    }
  }
  out_ << std::flush;
  return true;
}

bool Phone::open() {
  // Without adb, Termux's own am.
  const std::vector<std::string> argv =
      serial_
          ? adb_.command(*serial_, {"shell", "am", "start", "-n", activity_})
          : termux(access_, {"am", "start", "-n", activity_});
  const Captured started = quiet(runner_, 60, argv);
  return started.ok() && !started.out.contains("Error") &&
         !started.out.contains("does not exist");
}

bool Phone::follow_log() {
  if (!serial_) {
    out_ << "\nmaestro: --log needs adb\n" << std::flush;
    return false;
  }
  std::string pid;
  for (int attempt = 0; attempt < 10 && pid.empty(); ++attempt) {
    if (attempt > 0) runner_.sleep(1);
    pid = trimmed(
        quiet(runner_, 60, adb_.command(*serial_, {"shell", "pidof", package_}))
            .out);
  }
  if (pid.empty()) {
    out_ << "\nmaestro: the app is not running, so there is no log to "
            "follow\n"
         << std::flush;
    return false;
  }
  out_ << std::format("\n==> log of {} (pid {}); Ctrl+C to stop\n", package_,
                      pid)
       << std::flush;
  runner_.stream(adb_.command(*serial_, {"logcat", "--pid=" + pid, "*:I"}),
                 [this](std::string_view line) {
                   if (std::ranges::none_of(kNoise, [&](std::string_view tag) {
                         return line.contains(tag);
                       })) {
                     out_ << line << std::flush;
                   }
                 });
  return true;
}

std::optional<PhoneShell> phone_shell(Runner& runner, Adb& adb,
                                      Alerts& alerts) {
  if (const std::optional<std::string> serial = adb.connect()) {
    return [&runner, &adb, serial = *serial](const std::string& command) {
      return quiet(runner, 120, adb.command(serial, {"shell", command})).out;
    };
  }
  alerts.no_adb("the boost goes on through rish (Shizuku), if it answers");
  if (!Rish(runner).works()) return std::nullopt;
  return [&runner](const std::string& command) {
    return Rish(runner).run(command);
  };
}

InstallStep::InstallStep(Runner& runner, PhoneAccess access, std::ostream& out,
                         Adb::Ask ask)
    : runner_(runner),
      access_(access),
      out_(out),
      alerts_(runner, access, out),
      adb_(runner, access, alerts_, out, std::move(ask)) {}

bool InstallStep::run(const fs::path& apk, const std::string& package,
                      const std::string& activity,
                      const InstallRequest& request) {
  const std::optional<std::string> serial =
      adb_.serial(request.port, request.prompt);
  if (request.connect_only) return serial.has_value();
  if (request.log_only) {
    return Phone(runner_, access_, adb_, serial, package, activity, out_)
        .follow_log();
  }
  if (!serial && !Rish(runner_).works()) {
    alerts_.no_access("O APK está pronto, mas não dá para instalar.");
    out_ << (access_.on_pc
                 ? "\nmaestro: no adb to install with: give the wireless "
                   "debugging port (-P PORT, Developer options > Wireless "
                   "debugging) and run again: what is built stays built\n"
                 : "\nmaestro: no adb and no Shizuku to install with. Start "
                   "Shizuku (then `native --adb` finds the wireless debugging "
                   "port by itself) and run again: what is built stays "
                   "built\n")
         << std::flush;
    return false;
  }
  Phone phone(runner_, access_, adb_, serial, package, activity, out_);
  if (!phone.install(apk)) return false;
  if (request.open) {
    out_ << "\n==> open\n" << std::flush;
    const auto began = std::chrono::steady_clock::now();
    if (!phone.open()) {
      out_ << "\nmaestro: could not open the app\n" << std::flush;
      return false;
    }
    const std::chrono::duration<double> took =
        std::chrono::steady_clock::now() - began;
    out_ << std::format("==> open: {:.1f} s\n", took.count()) << std::flush;
  }
  if (request.log) return phone.follow_log();
  return true;
}

}  // namespace maestro
