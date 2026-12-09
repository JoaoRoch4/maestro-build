// SPDX-License-Identifier: BSD-3-Clause

#ifndef MAESTRO_ONLINECLOCK_H
#define MAESTRO_ONLINECLOCK_H

#include <PCH.h>

#include "maestrobase.h"

namespace maestro {

/**
 * The hour from the internet (the user, 2026-12-09: "ajusta o relogio online
 * ja que o proot e termux erram", "online nao depende de plataforma pra pegar
 * o horario", "baixa uma biblioteca de web no vcpkg para o proprio app
 * acessar a hora", "daai nao depende de gh instalado", "colaca uns fallback
 * tipo time.microsoft.com e outros").
 *
 * maestro asks a few big sites over HTTPS with cpp-httplib, in its own
 * process: no gh, no curl, the same on every system. An answer's Date
 * header is the hour in UTC; the time zone stays the system's. The offset
 * is the median of what the sites that answered say, so one wrong site
 * doesn't move it: GitHub's API, the first choice, answered with a Date up
 * to 14 s old (a cache), while these three agreed with each other and the
 * system within a second (measured 2026-12-09). time.windows.com and
 * time.cloudflare.com speak NTP only, which isn't the web. RunLog::clock()
 * adds the offset to the hours it writes.
 */
class OnlineClock : public MaestroBase {
 public:
  /** The sites asked, in this order. */
  static constexpr auto kServers = std::to_array<std::string_view>(
      {"www.microsoft.com", "www.google.com", "www.cloudflare.com"});

  /**
   * Within this many seconds the system's clock is taken as right: Date
   * counts whole seconds, and the request takes about one.
   */
  static constexpr std::int64_t kTolerance = 2;

  /** The Date header of server's answer, or nullopt when there was none. */
  using Ask = std::optional<std::string> (*)(std::string_view server);

  /** What the sites said. */
  struct Reading {
    std::int64_t offset = 0;               /**< The median, in seconds. */
    std::vector<std::string_view> servers; /**< The ones that answered. */
    bool operator==(const Reading&) const = default;
  };

  /** ask: the request, ask_server() unless a test's stand-in. */
  explicit OnlineClock(Ask ask = ask_server);

  /**
   * HTTP's Date (IMF-fixdate: `Wed, 09 Dec 2026 19:40:15 GMT`) as seconds
   * since 1970, in UTC; nullopt if it isn't one.
   */
  [[nodiscard]] static std::optional<std::int64_t> date_of(
      std::string_view value);

  /**
   * How far a site's hour (online) is ahead of the system's, whose clock
   * read before and after the request: online less their middle, 0 within
   * kTolerance.
   */
  static std::int64_t offset_of(std::int64_t online, std::int64_t before,
                                std::int64_t after);

  /** The middle of offsets (of the two middle ones, their mean); 0 empty. */
  static std::int64_t median(std::vector<std::int64_t> offsets);

  /**
   * The first CA bundle (the certificates HTTPS trusts) that exists:
   * $SSL_CERT_FILE, then Termux's, Fedora's, Debian's and Ubuntu's,
   * Alpine's. OpenSSL from vcpkg looks for them in vcpkg's own build
   * folder, which isn't there when maestro runs. nullopt for none (Windows:
   * cpp-httplib reads the system's store).
   */
  [[nodiscard]] static std::optional<std::string> ca_bundle();

  /**
   * The Date of https://server/, asked with ca_bundle() and a few seconds'
   * wait at most; nullopt without network or an answer.
   */
  [[nodiscard]] static std::optional<std::string> ask_server(
      std::string_view server);

  /** The reading as maestro's lines say it: `+0s from www.google.com, …`. */
  static std::string describe(const std::optional<Reading>& reading);

  /** Every site asked; nullopt when none told the hour. */
  [[nodiscard]] std::optional<Reading> measure() const;

 private:
  Ask ask_;
};

}  // namespace maestro

#endif  // MAESTRO_ONLINECLOCK_H
