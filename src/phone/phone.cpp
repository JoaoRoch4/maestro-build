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

bool all_digits(std::string_view text) {
  return !text.empty() && std::ranges::all_of(text, [](char letter) {
    return letter >= '0' && letter <= '9';
  });
}

// adb's messages (adb's protocol.txt): a header of six little-endian 32-bit
// words (command, arg0, arg1, payload length, payload checksum, command's
// complement), then the payload.
constexpr std::uint32_t kCnxn = 0x4e584e43;  // "CNXN"
constexpr std::uint32_t kStls = 0x534c5453;  // "STLS"
constexpr std::uint32_t kAuth = 0x48545541;  // "AUTH"
constexpr std::uint32_t kAdbVersion = 0x01000001;
constexpr std::uint32_t kMaxPayload = 1024U * 1024U;
constexpr std::size_t kHeaderSize = 24;

void put_word(std::vector<std::byte>& bytes, std::uint32_t word) {
  for (int shift = 0; shift < 32; shift += 8) {
    bytes.push_back(static_cast<std::byte>((word >> shift) & 0xffU));
  }
}

std::uint32_t word_at(std::span<const std::byte> bytes, std::size_t index) {
  std::uint32_t word = 0;
  for (std::size_t i = 0; i < 4; ++i) {
    word |= std::to_integer<std::uint32_t>(bytes[(index * 4) + i]) << (8 * i);
  }
  return word;
}

// A non-blocking TCP socket, closed when it goes.
class Socket : public MaestroBase {
 public:
  Socket()
      : fd_(::socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0)) {}
  Socket(const Socket&) = delete;
  Socket& operator=(const Socket&) = delete;
  Socket(Socket&& other) noexcept : fd_(std::exchange(other.fd_, -1)) {}
  Socket& operator=(Socket&&) = delete;
  ~Socket() {
    if (fd_ >= 0) ::close(fd_);
  }

  int fd() const { return fd_; }
  bool ok() const { return fd_ >= 0; }

 private:
  int fd_;
};

enum class Dial { kRefused, kPending, kOpen };

// Starts a connection to 127.0.0.1:port; the loopback usually answers at
// once, else it is pending.
Dial dial(const Socket& socket, int port) {
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_port = htons(static_cast<std::uint16_t>(port));
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  // connect() takes the generic sockaddr every address is passed as.
  if (::connect(socket.fd(), std::bit_cast<const sockaddr*>(&address),
                sizeof(address)) == 0) {
    return Dial::kOpen;
  }
  return errno == EINPROGRESS ? Dial::kPending : Dial::kRefused;
}

// Whether a pending connection was made (SO_ERROR is 0 once it is writable).
bool made(const Socket& socket) {
  int error = 0;
  socklen_t size = sizeof(error);
  return ::getsockopt(socket.fd(), SOL_SOCKET, SO_ERROR, &error, &size) == 0 &&
         error == 0;
}

// The ports from first to last that take a connection, a batch of sockets
// at a time (the open files' limit), each batch given kWait to answer.
std::vector<int> open_ports(int first, int last) {
  constexpr int kBatch = 256;
  constexpr auto kWait = std::chrono::milliseconds(300);
  std::vector<int> open;
  for (int start = first; start <= last; start += kBatch) {
    const int end = std::min(last, start + kBatch - 1);
    std::vector<std::pair<int, Socket>> pending;
    for (int port = start; port <= end; ++port) {
      Socket socket;
      if (!socket.ok()) continue;
      switch (dial(socket, port)) {
        case Dial::kOpen:
          open.push_back(port);
          break;
        case Dial::kPending:
          pending.emplace_back(port, std::move(socket));
          break;
        case Dial::kRefused:
          break;
      }
    }
    const auto deadline = std::chrono::steady_clock::now() + kWait;
    while (!pending.empty() && std::chrono::steady_clock::now() < deadline) {
      std::vector<pollfd> watched;
      for (const auto& [port, socket] : pending) {
        watched.push_back({.fd = socket.fd(), .events = POLLOUT, .revents = 0});
      }
      const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
          deadline - std::chrono::steady_clock::now());
      if (::poll(watched.data(), static_cast<nfds_t>(watched.size()),
                 static_cast<int>(std::max<std::int64_t>(left.count(), 0))) <=
          0) {
        break;
      }
      std::vector<std::pair<int, Socket>> still;
      for (std::size_t i = 0; i < pending.size(); ++i) {
        if (watched[i].revents == 0) {
          still.push_back(std::move(pending[i]));
        } else if ((watched[i].revents & POLLOUT) != 0 &&
                   made(pending[i].second)) {
          open.push_back(pending[i].first);
        }
      }
      pending = std::move(still);
    }
  }
  std::ranges::sort(open);
  return open;
}

// Whether 127.0.0.1:port answers adb's CNXN as adbd does, within kWait.
bool answers_like_adbd(int port) {
  constexpr int kWait = 1000;  // milliseconds
  Socket socket;
  if (!socket.ok()) return false;
  const Dial dialed = dial(socket, port);
  if (dialed == Dial::kRefused) return false;
  if (dialed == Dial::kPending) {
    pollfd watched{.fd = socket.fd(), .events = POLLOUT, .revents = 0};
    if (::poll(&watched, 1, kWait) != 1 || !made(socket)) return false;
  }
  const std::vector<std::byte> message = adb_connect_message();
  if (::send(socket.fd(), message.data(), message.size(), MSG_NOSIGNAL) !=
      static_cast<ssize_t>(message.size())) {
    return false;
  }
  std::array<std::byte, kHeaderSize> header{};
  std::size_t got = 0;
  while (got < header.size()) {
    pollfd watched{.fd = socket.fd(), .events = POLLIN, .revents = 0};
    if (::poll(&watched, 1, kWait) != 1) return false;
    const std::span<std::byte> rest = std::span(header).subspan(got);
    const ssize_t read = ::recv(socket.fd(), rest.data(), rest.size(), 0);
    if (read <= 0) return false;
    got += static_cast<std::size_t>(read);
  }
  return is_adbd_answer(header);
}

}  // namespace

std::vector<std::byte> adb_connect_message() {
  constexpr std::string_view kPayload("host::\0", 7);
  std::uint32_t checksum = 0;
  for (const char letter : kPayload) {
    checksum += static_cast<unsigned char>(letter);
  }
  std::vector<std::byte> message;
  put_word(message, kCnxn);
  put_word(message, kAdbVersion);
  put_word(message, kMaxPayload);
  put_word(message, static_cast<std::uint32_t>(kPayload.size()));
  put_word(message, checksum);
  put_word(message, kCnxn ^ 0xffffffffU);
  for (const char letter : kPayload) {
    message.push_back(static_cast<std::byte>(letter));
  }
  return message;
}

bool is_adbd_answer(std::span<const std::byte> header) {
  if (header.size() < kHeaderSize) return false;
  const std::uint32_t command = word_at(header, 0);
  const bool known = command == kStls || command == kAuth || command == kCnxn;
  return known && word_at(header, 5) == (command ^ 0xffffffffU);
}

PortScan scan_ports(int first, int last) {
  PortScan found;
  found.open = open_ports(first, last);
  for (const int port : found.open) {
    if (answers_like_adbd(port)) found.adbd.push_back(port);
  }
  return found;
}

PortScan scan_phone_ports() {
  return scan_ports(kFirstAdbdPort, kLastAdbdPort);
}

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
         Ask ask, Scan scan, fs::path memory)
    : runner_(runner),
      access_(access),
      alerts_(alerts),
      out_(out),
      ask_(std::move(ask)),
      scan_(std::move(scan)),
      memory_(std::move(memory)) {}

AdbMemory Adb::recalled() const {
  if (memory_.empty()) return {};
  auto config = load_config(memory_);
  return config ? config->adb : AdbMemory{};
}

void Adb::remember(const std::string& serial, const std::string& port) {
  if (memory_.empty()) return;
  // The serial's own port (127.0.0.1:38807), else the one connected on (an
  // mDNS serial has none).
  const std::string own = serial.substr(serial.rfind(':') + 1);
  const std::string kept = all_digits(own) ? own : port;
  if (!all_digits(kept)) return;
  auto config = load_config(memory_);
  if (!config) return;
  config->adb = {.port = kept,
                 .connected = static_cast<std::int64_t>(std::time(nullptr))};
  if (auto error = save_config(memory_, *config)) {
    out_ << std::format("(adb's port not remembered: {})\n", *error);
  }
}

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
  // Whatever connects, its port is kept for the next run.
  auto kept = [this](std::optional<std::string> serial, const std::string& on) {
    if (serial) remember(*serial, on);
    return serial;
  };
  if (!port.empty()) {
    if (auto serial = connect(port)) return kept(serial, port);
    out_ << std::format("(could not connect on port {})\n", port);
  }
  const AdbMemory memory = recalled();
  if (!memory.port.empty() && memory.port != port) {
    if (auto serial = connect(memory.port)) return kept(serial, memory.port);
  }
  // adbd known by its answer: neither Shizuku nor mDNS. Not the PC's ports.
  PortScan scanned;
  const bool scans = !access_.on_pc && scan_;
  if (scans) {
    scanned = scan_();
    for (const int found : scanned.adbd) {
      const std::string found_port = std::to_string(found);
      if (found_port == port || found_port == memory.port) continue;
      out_ << std::format("(adbd answers on port {})\n", found_port);
      if (auto serial = connect(found_port)) return kept(serial, found_port);
    }
  }
  if (auto serial = connect()) return kept(serial, {});
  for (const std::string& found : mdns_ports()) {
    out_ << std::format("(wireless debugging announced over mDNS on port {})\n",
                        found);
    if (auto serial = connect(found)) return kept(serial, found);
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
        if (auto serial = connect(port_typed)) return kept(serial, port_typed);
      }
    }
  }
  if (scans && !scanned.adbd.empty()) {
    // adbd is there and turned Termux's key away: never paired, or Android
    // dropped the pairing (7 days unused, Android 11 and later).
    out_ << "(adbd answers, but not to Termux's key: pair it once with "
            "`maestro pair <code> [port]`, the code of Developer options > "
            "Wireless debugging > Pair device with pairing code)\n";
  } else if (scans) {
    out_ << "(nothing on the phone's ports answers like adbd: is Wireless "
            "debugging on?)\n";
  }
  const std::int64_t now = std::time(nullptr);
  if (memory.connected != 0 && now - memory.connected > kPairingLapse) {
    out_ << "(adb last connected over 7 days ago: Android drops a pairing "
            "unused that long, unless Developer options' \"Disable adb "
            "authorization timeout\" is on)\n";
  }
  alerts_.no_adb("can't install or follow the app's log through it");
  return std::nullopt;
}

bool Adb::pair(const std::string& code, const std::string& port) {
  if (code.size() != 6 || !all_digits(code)) {
    out_ << "The pairing code is the 6 digits of Developer options > "
            "Wireless debugging > Pair device with pairing code: maestro "
            "pair <code> [port]\n";
    return false;
  }
  std::vector<std::string> addresses;
  if (access_.on_pc) {
    if (port.empty()) {
      out_ << "On the PC, give the pairing port too: maestro pair <code> "
              "<port>\n";
      return false;
    }
    for (const std::string_view host : kPhoneHosts) {
      addresses.push_back(std::format("{}:{}", host, port));
    }
  } else if (!port.empty()) {
    addresses.push_back("127.0.0.1:" + port);
  } else if (scan_) {
    // The pairing port is open while its dialog shows, and isn't adbd's.
    const PortScan scanned = scan_();
    for (const int open : scanned.open) {
      if (!std::ranges::contains(scanned.adbd, open)) {
        addresses.push_back(std::format("127.0.0.1:{}", open));
      }
    }
  }
  if (addresses.empty()) {
    out_ << "No pairing port: is the Pair device with pairing code dialog "
            "open on the phone?\n";
    return false;
  }
  for (const std::string& address : addresses) {
    const Captured said =
        quiet(runner_, 30, termux(access_, {"adb", "pair", address, code}));
    if (said.out.contains("Successfully paired")) {
      out_ << std::format(
          "Paired on {}: the phone keeps Termux's adb key, and maestro finds "
          "the port by itself from now on.\n",
          address);
      // Connected now, its port remembered; pair answers the pairing.
      static_cast<void>(serial({}, /*prompt=*/false));
      return true;
    }
  }
  out_ << "Not paired: a wrong code or port, or the dialog closed.\n";
  return false;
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
    grant_special_access(dumpsys.out);
  } else {
    grant_special_access(Rish(runner_).run("dumpsys package " + package_));
  }
  out_ << std::flush;
  return true;
}

void Phone::grant_special_access(std::string_view package_dump) {
  std::string asked;
  for (const std::string_view access : kSpecialAccess) {
    if (package_dump.contains(std::format("android.permission.{}", access))) {
      asked += std::format(" {}", access);
    }
  }
  if (asked.empty()) return;
  // One shell for them all: rish takes seconds to start. The app's uid too,
  // where Android's own Settings writes some of them, and which wins.
  const std::string command = std::format(
      "for op in{0}; do appops set --uid {1} $op allow; "
      "appops set {1} $op allow; "
      "appops get {1} $op | grep -q allow && echo on $op; done",
      asked, package_);
  const std::string answer =
      serial_
          ? quiet(runner_, 60, adb_.command(*serial_, {"shell", command})).out
          : Rish(runner_).run(command);
  std::string on;
  std::string refused;
  for (const std::string_view access : kSpecialAccess) {
    if (!asked.contains(std::format(" {}", access))) continue;
    std::string& list =
        answer.contains(std::format("on {}", access)) ? on : refused;
    list += std::format("{}{}", list.empty() ? "" : ", ", access);
  }
  if (!on.empty()) out_ << std::format("special access on: {}\n", on);
  if (!refused.empty()) {
    out_ << std::format(
        "maestro: Android didn't switch on {}: Settings, Apps, Special "
        "access\n",
        refused);
  }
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
  // Followed until Ctrl+C: its exit says nothing.
  static_cast<void>(runner_.stream(
      adb_.command(*serial_, {"logcat", "--pid=" + pid, "*:I"}),
      [this](std::string_view line) {
        if (std::ranges::none_of(kNoise, [&](std::string_view tag) {
              return line.contains(tag);
            })) {
          out_ << line << std::flush;
        }
      }));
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
                         Adb::Ask ask, Adb::Scan scan, fs::path memory)
    : runner_(runner),
      access_(access),
      out_(out),
      alerts_(runner, access, out),
      adb_(runner, access, alerts_, out, std::move(ask), std::move(scan),
           std::move(memory)) {}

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
