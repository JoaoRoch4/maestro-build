// SPDX-License-Identifier: BSD-3-Clause

#include "onlineclock.h"

#include <PCH.h>

#include "host.h"

namespace maestro {

namespace fs = std::filesystem;

namespace {

// IMF-fixdate's months, in their order.
constexpr auto kMonthNames =
    std::to_array<std::string_view>({"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                     "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"});

// Where each system keeps its CA bundle, in the order they are tried.
constexpr auto kCaBundles = std::to_array<std::string_view>({
    "/data/data/com.termux/files/usr/etc/tls/cert.pem",  // Termux
    "/etc/pki/tls/certs/ca-bundle.crt",                  // Fedora, RHEL
    "/etc/ssl/certs/ca-certificates.crt",                // Debian, Ubuntu
    "/etc/ssl/cert.pem",                                 // Alpine, the BSDs
});

static_assert(kCaBundles.front().starts_with(Host::kTermuxPrefix));

// How long the request waits for each part (connecting, sending, reading).
constexpr std::chrono::seconds kClockWait{3};

constexpr std::int64_t kDaySeconds = std::int64_t{24} * 60 * 60;

// count digits of text from at as a number; nullopt if any isn't one.
std::optional<int> number_at(std::string_view text, std::size_t at,
                             std::size_t count) {
  if (at + count > text.size()) return std::nullopt;
  const std::string_view part = text.substr(at, count);
  int value = 0;
  const auto [end, error] =
      std::from_chars(part.data(), part.data() + part.size(), value);
  if (error != std::errc() || end != part.data() + part.size()) {
    return std::nullopt;
  }
  return value;
}

}  // namespace

OnlineClock::OnlineClock(Ask ask) : ask_(ask) {}

std::optional<std::int64_t> OnlineClock::date_of(std::string_view value) {
  // The day's name and a comma, then `09 Dec 2026 19:40:15 GMT`.
  const std::size_t comma = value.find(", ");
  if (comma == std::string_view::npos) return std::nullopt;
  const std::string_view rest = value.substr(comma + 2);
  if (rest.size() != 24 || rest[2] != ' ' || rest[6] != ' ' ||
      rest[11] != ' ' || rest[14] != ':' || rest[17] != ':' ||
      rest.substr(20) != " GMT") {
    return std::nullopt;
  }
  const std::optional<int> day = number_at(rest, 0, 2);
  const std::optional<int> year = number_at(rest, 7, 4);
  const std::optional<int> hour = number_at(rest, 12, 2);
  const std::optional<int> minute = number_at(rest, 15, 2);
  const std::optional<int> second = number_at(rest, 18, 2);
  const auto month = std::ranges::find(kMonthNames, rest.substr(3, 3));
  if (!day || !year || !hour || !minute || !second ||
      month == kMonthNames.end() || *hour > 23 || *minute > 59 ||
      *second > 60) {
    return std::nullopt;
  }
  // The calendar of <chrono>: the same on every system, no timegm().
  const std::chrono::year_month_day date{
      std::chrono::year{*year},
      std::chrono::month{
          static_cast<unsigned>(month - kMonthNames.begin() + 1)},
      std::chrono::day{static_cast<unsigned>(*day)}};
  if (!date.ok()) return std::nullopt;
  const std::int64_t days =
      std::chrono::sys_days{date}.time_since_epoch().count();
  return (days * kDaySeconds) + (*hour * std::int64_t{3600}) +
         (*minute * std::int64_t{60}) + *second;
}

std::int64_t OnlineClock::offset_of(std::int64_t online, std::int64_t before,
                                    std::int64_t after) {
  const std::int64_t middle = before + ((after - before) / 2);
  const std::int64_t offset = online - middle;
  return (offset >= -kTolerance && offset <= kTolerance) ? 0 : offset;
}

std::optional<std::string> OnlineClock::ca_bundle() {
  if (const char* named = std::getenv("SSL_CERT_FILE");
      named != nullptr && *named != '\0') {
    return std::string(named);
  }
  const auto found =
      std::ranges::find_if(kCaBundles, [](std::string_view path) {
        std::error_code error;
        return fs::exists(path, error);
      });
  if (found == kCaBundles.end()) return std::nullopt;
  return std::string(*found);
}

std::int64_t OnlineClock::median(std::vector<std::int64_t> offsets) {
  if (offsets.empty()) return 0;
  std::ranges::sort(offsets);
  const std::size_t half = offsets.size() / 2;
  if (offsets.size() % 2 == 1) return offsets[half];
  return (offsets[half - 1] + offsets[half]) / 2;
}

std::optional<std::string> OnlineClock::ask_server(std::string_view server) {
  httplib::Client client{std::format("https://{}", server)};
  if (const std::optional<std::string> bundle = ca_bundle()) {
    client.set_ca_cert_path(*bundle);
  }
  client.set_connection_timeout(kClockWait);
  client.set_write_timeout(kClockWait);
  client.set_read_timeout(kClockWait);
  // A plain name of the program, nothing of whoever runs it.
  const httplib::Result answer =
      client.Head("/", httplib::Headers{{"User-Agent", "maestro"}});
  // Any status carries the hour: a redirect or a refusal too.
  if (!answer || !answer->has_header("Date")) return std::nullopt;
  return answer->get_header_value("Date");
}

std::string OnlineClock::describe(const std::optional<Reading>& reading) {
  if (!reading || reading->servers.empty()) {
    return "the system's (no site answered)";
  }
  std::string names;
  for (const std::string_view server : reading->servers) {
    names += std::format("{}{}", names.empty() ? "" : ", ", server);
  }
  return std::format("{:+}s from {}", reading->offset, names);
}

std::optional<OnlineClock::Reading> OnlineClock::measure() const {
  Reading reading;
  std::vector<std::int64_t> offsets;
  for (const std::string_view server : kServers) {
    // Each site's own request between the two reads of the system's clock.
    const std::int64_t before = std::time(nullptr);
    const std::optional<std::string> value = ask_(server);
    const std::int64_t after = std::time(nullptr);
    const std::optional<std::int64_t> online =
        value ? date_of(*value) : std::nullopt;
    if (!online) continue;
    offsets.push_back(offset_of(*online, before, after));
    reading.servers.push_back(server);
  }
  if (offsets.empty()) return std::nullopt;
  reading.offset = median(std::move(offsets));
  return reading;
}

}  // namespace maestro
