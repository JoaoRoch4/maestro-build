// SPDX-License-Identifier: BSD-3-Clause

// The hour from the internet: HTTP's Date read, how far the system's clock
// is from it, and what maestro's lines say. No network: the request is a
// stand-in.

#include <PCH.h>

#include "onlineclock.h"

using maestro::OnlineClock;

TEST_CASE("HTTP's Date as seconds since 1970", "[onlineclock]") {
  CHECK(OnlineClock::date_of("Thu, 01 Jan 1970 00:00:00 GMT") == 0);
  CHECK(OnlineClock::date_of("Wed, 09 Dec 2026 19:40:15 GMT") == 1796845215);
  CHECK(OnlineClock::date_of("Sat, 29 Feb 2020 12:00:00 GMT") == 1582977600);
  // No such day, month or hour.
  CHECK_FALSE(
      OnlineClock::date_of("Tue, 31 Feb 2026 00:00:00 GMT").has_value());
  CHECK_FALSE(
      OnlineClock::date_of("Wed, 09 Foo 2026 19:40:15 GMT").has_value());
  CHECK_FALSE(
      OnlineClock::date_of("Wed, 09 Dec 2026 24:00:00 GMT").has_value());
  // Only IMF-fixdate, in GMT: what GitHub sends.
  CHECK_FALSE(
      OnlineClock::date_of("Wed, 09 Dec 2026 19:40:15 UTC").has_value());
  CHECK_FALSE(
      OnlineClock::date_of("Wednesday, 09-Dec-26 19:40:15 GMT").has_value());
  CHECK_FALSE(OnlineClock::date_of("").has_value());
}

TEST_CASE("the offset: the internet's hour less the request's middle",
          "[onlineclock]") {
  CHECK(OnlineClock::offset_of(1000, 1000, 1001) == 0);
  // Within two seconds the system's clock is right.
  CHECK(OnlineClock::offset_of(1002, 1000, 1000) == 0);
  CHECK(OnlineClock::offset_of(998, 1000, 1000) == 0);
  CHECK(OnlineClock::offset_of(1003, 1000, 1000) == 3);
  CHECK(OnlineClock::offset_of(940, 1000, 1002) == -61);
  CHECK(OnlineClock::offset_of(4600, 1000, 1000) == 3600);
}

TEST_CASE("the median of what the sites said", "[onlineclock]") {
  CHECK(OnlineClock::median({}) == 0);
  CHECK(OnlineClock::median({7}) == 7);
  CHECK(OnlineClock::median({0, -14, 0}) == 0);
  CHECK(OnlineClock::median({0, 10}) == 5);
}

namespace {

// HTTP's Date of now, as a site that is right says it.
std::optional<std::string> date_now() {
  return std::format("{:%a, %d %b %Y %H:%M:%S} GMT",
                     std::chrono::floor<std::chrono::seconds>(
                         std::chrono::system_clock::now()));
}

}  // namespace

TEST_CASE("measuring with stand-ins for the sites", "[onlineclock]") {
  // No site answered, or none with a date: nothing measured.
  CHECK_FALSE(OnlineClock([](std::string_view) -> std::optional<std::string> {
                return std::nullopt;
              })
                  .measure()
                  .has_value());
  CHECK_FALSE(OnlineClock([](std::string_view) -> std::optional<std::string> {
                return "not a date";
              })
                  .measure()
                  .has_value());
  // One wrong site, as GitHub's API was (a Date 14 s old): the other two win.
  const std::optional<OnlineClock::Reading> one_wrong =
      OnlineClock([](std::string_view server) -> std::optional<std::string> {
        if (server == "www.google.com") return "Fri, 01 Jan 2100 00:00:00 GMT";
        return date_now();
      }).measure();
  REQUIRE(one_wrong.has_value());
  CHECK(one_wrong->offset == 0);
  CHECK(one_wrong->servers.size() == 3);
  // Only one answered: its word.
  const std::optional<OnlineClock::Reading> alone =
      OnlineClock([](std::string_view server) -> std::optional<std::string> {
        if (server != "www.cloudflare.com") return std::nullopt;
        return "Fri, 01 Jan 2100 00:00:00 GMT";
      }).measure();
  REQUIRE(alone.has_value());
  CHECK(alone->offset > std::int64_t{365} * 24 * 60 * 60);
  CHECK(alone->servers == std::vector<std::string_view>{"www.cloudflare.com"});
}

TEST_CASE("the reading as maestro's lines say it", "[onlineclock]") {
  CHECK(OnlineClock::describe(OnlineClock::Reading{
            .offset = 0, .servers = {"www.microsoft.com", "www.google.com"}}) ==
        "+0s from www.microsoft.com, www.google.com");
  CHECK(OnlineClock::describe(OnlineClock::Reading{
            .offset = -61, .servers = {"www.cloudflare.com"}}) ==
        "-61s from www.cloudflare.com");
  CHECK(OnlineClock::describe(std::nullopt) ==
        "the system's (no site answered)");
}

TEST_CASE("the CA bundle: $SSL_CERT_FILE first", "[onlineclock]") {
  setenv("SSL_CERT_FILE", "/somewhere/cert.pem", 1);
  CHECK(OnlineClock::ca_bundle() == "/somewhere/cert.pem");
  unsetenv("SSL_CERT_FILE");
}
