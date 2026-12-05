// SPDX-License-Identifier: BSD-3-Clause

// vcpkg.json's libraries for the plans ahead and for agents (the user,
// 2026-12-05: "para uns planos pro futuro", "ponte de debug pra agentes"),
// each linked and answering, with no network and no file. Their headers in
// src/PCH.h only show they compile: a library Bionic can't link (a missing
// system library, a symbol of the wrong libc++) shows only once a symbol of
// it is used.
#include <PCH.h>

namespace {

#ifdef CPPHTTPLIB_OPENSSL_SUPPORT
constexpr bool kHttplibTls = true;
#else
constexpr bool kHttplibTls = false;
#endif

}  // namespace

TEST_CASE("curl is built on OpenSSL", "[libraries]") {
  const curl_version_info_data* info = curl_version_info(CURLVERSION_NOW);
  REQUIRE(info != nullptr);
  CHECK_FALSE(std::string_view(info->version).empty());
  CHECK((info->features & CURL_VERSION_SSL) != 0);
  REQUIRE(info->ssl_version != nullptr);
  CHECK(std::string_view(info->ssl_version).starts_with("OpenSSL"));
}

TEST_CASE("SQLite answers a query in memory", "[libraries]") {
  sqlite3* opened = nullptr;
  const int status = sqlite3_open(":memory:", &opened);
  const std::unique_ptr<sqlite3, decltype(&sqlite3_close)> db(opened,
                                                              &sqlite3_close);
  REQUIRE(status == SQLITE_OK);
  sqlite3_stmt* prepared = nullptr;
  REQUIRE(sqlite3_prepare_v2(db.get(), "SELECT 6 * 7", -1, &prepared,
                             nullptr) == SQLITE_OK);
  const std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> statement(
      prepared, &sqlite3_finalize);
  REQUIRE(sqlite3_step(statement.get()) == SQLITE_ROW);
  CHECK(sqlite3_column_int(statement.get(), 0) == 42);
}

TEST_CASE("libgit2 has HTTPS and SSH", "[libraries]") {
  REQUIRE(git_libgit2_init() > 0);
  const int features = git_libgit2_features();
  git_libgit2_shutdown();
  CHECK((features & GIT_FEATURE_HTTPS) != 0);
  CHECK((features & GIT_FEATURE_SSH) != 0);
}

TEST_CASE("cpp-httplib is built on OpenSSL", "[libraries]") {
  STATIC_CHECK(kHttplibTls);
  httplib::Server server;
  server.Get("/ping", [](const httplib::Request& /*request*/,
                         httplib::Response& response) {
    response.set_content("pong", "text/plain");
  });
  CHECK(server.is_valid());
  // An https client makes its OpenSSL context at once; it connects only on
  // a request, which this never makes.
  const httplib::Client client("https://127.0.0.1:1");
  CHECK(client.is_valid());
}
