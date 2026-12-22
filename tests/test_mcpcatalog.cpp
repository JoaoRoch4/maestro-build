// SPDX-License-Identifier: BSD-3-Clause

// The MCP catalog's pure part (mcpcatalog.h; the user, 2026-12-22:
// "termina o mcp do maestro com interface"): a project's .mcp.json read,
// a server's state from the settings files, the folder Claude Code logs it
// in, and the choice of on or off written into settings.local.json.

#include <PCH.h>

#include "mcpcatalog.h"

namespace {

// maestro's own .mcp.json, as committed.
constexpr std::string_view kMaestroMcpJson = R"({
  "mcpServers": {
    "owlview-build": {
      "type": "stdio",
      "command": "uv",
      "args": ["run", "--quiet", "--script", "../OwlView/buildmcp/server.py"]
    },
    "maestro-standalone": {
      "type": "stdio",
      "command": "uv",
      "args": ["run", "--quiet", "--script", "maestromcp/server.py"]
    },
    "maestro": {
      "type": "stdio",
      "command": "/data/data/com.termux/files/home/.local/bin/maestro",
      "args": ["mcp"]
    }
  }
})";

// The member named key of a JSON object, as a list of strings.
std::vector<std::string> strings_at(std::string_view json,
                                    const std::string& key) {
  const auto object =
      rfl::json::read<rfl::Generic>(std::string(json)).value().to_object();
  std::vector<std::string> out;
  const auto found = object.value().get(key);
  if (!found) return out;
  for (const rfl::Generic& item : found->to_array().value()) {
    out.push_back(item.to_string().value());
  }
  return out;
}

}  // namespace

namespace maestro {

TEST_CASE("read_mcp_json reads maestro's servers, sorted", "[mcp]") {
  const auto specs = read_mcp_json(kMaestroMcpJson);
  REQUIRE(specs);
  REQUIRE(specs->size() == 3);
  CHECK((*specs)[0].name == "maestro");
  CHECK((*specs)[1].name == "maestro-standalone");
  CHECK((*specs)[2].name == "owlview-build");
  CHECK((*specs)[0].transport == "stdio");
  CHECK((*specs)[0].command ==
        std::vector<std::string>{
            "/data/data/com.termux/files/home/.local/bin/maestro", "mcp"});
  CHECK(address_of((*specs)[0]) ==
        "/data/data/com.termux/files/home/.local/bin/maestro mcp");
}

TEST_CASE("an http server's address is its url", "[mcp]") {
  const auto specs = read_mcp_json(
      R"({"mcpServers":{"x":{"type":"http","url":"http://127.0.0.1:8730/mcp"}}})");
  REQUIRE(specs);
  REQUIRE(specs->size() == 1);
  CHECK((*specs)[0].transport == "http");
  CHECK(address_of((*specs)[0]) == "http://127.0.0.1:8730/mcp");
}

TEST_CASE("a server without type is stdio, its env names sorted", "[mcp]") {
  const auto specs = read_mcp_json(
      R"({"mcpServers":{"x":{"command":"node","env":{"B":"2","A":"1"}}}})");
  REQUIRE(specs);
  CHECK((*specs)[0].transport == "stdio");
  CHECK((*specs)[0].env_names == std::vector<std::string>{"A", "B"});
  CHECK((*specs)[0].env.at("B") == "2");
}

TEST_CASE("an unreadable .mcp.json is an error, not an empty list", "[mcp]") {
  CHECK_FALSE(read_mcp_json("{ \"mcpServers\": {} ,}"));
  CHECK_FALSE(read_mcp_json("[]"));
  CHECK_FALSE(read_mcp_json(R"({"other": 1})"));
}

TEST_CASE("state_of: the disabled list wins over every approval", "[mcp]") {
  const std::vector<std::string> both = {
      R"({"disabledMcpjsonServers":["x"],"enabledMcpjsonServers":["x"]})"};
  CHECK(std::holds_alternative<McpOff>(state_of("x", both)));
  const std::vector<std::string> all = {
      R"({"enableAllProjectMcpServers":true})",
      R"({"disabledMcpjsonServers":["x"]})"};
  CHECK(std::holds_alternative<McpOff>(state_of("x", all)));
}

TEST_CASE("state_of: approved by name or by enableAll, else pending", "[mcp]") {
  const std::vector<std::string> named = {R"({"enabledMcpjsonServers":["x"]})"};
  CHECK(std::holds_alternative<McpOn>(state_of("x", named)));
  const std::vector<std::string> all = {
      R"({"enableAllProjectMcpServers":true})"};
  CHECK(std::holds_alternative<McpOn>(state_of("x", all)));
  CHECK(std::holds_alternative<McpPending>(state_of("x", {})));
  // A settings file that isn't JSON says nothing.
  const std::vector<std::string> broken = {"not json"};
  CHECK(std::holds_alternative<McpPending>(state_of("x", broken)));
}

TEST_CASE("state_of: a name that starts another isn't it", "[mcp]") {
  const std::vector<std::string> other = {
      R"({"disabledMcpjsonServers":["maestro-standalone"]})"};
  CHECK(std::holds_alternative<McpPending>(state_of("maestro", other)));
}

TEST_CASE("claude_slug is Claude Code's folder name for a path", "[mcp]") {
  CHECK(claude_slug("/data/data/com.termux/files/home/projects/OwlView") ==
        "-data-data-com-termux-files-home-projects-OwlView");
  CHECK(claude_slug("/home/joao") == "-home-joao");
  CHECK(claude_slug("/a/b_c.d") == "-a-b-c-d");
}

TEST_CASE("set_server_enabled moves a name between the two lists", "[mcp]") {
  const auto off = set_server_enabled("", "x", false);
  REQUIRE(off);
  CHECK(strings_at(*off, "disabledMcpjsonServers") ==
        std::vector<std::string>{"x"});
  CHECK(strings_at(*off, "enabledMcpjsonServers").empty());
  const auto on = set_server_enabled(*off, "x", true);
  REQUIRE(on);
  CHECK(strings_at(*on, "enabledMcpjsonServers") ==
        std::vector<std::string>{"x"});
  CHECK(strings_at(*on, "disabledMcpjsonServers").empty());
  const auto again = set_server_enabled(*on, "x", true);
  REQUIRE(again);
  CHECK(strings_at(*again, "enabledMcpjsonServers") ==
        std::vector<std::string>{"x"});
}

TEST_CASE("set_server_enabled keeps the keys the user wrote", "[mcp]") {
  constexpr std::string_view kMine =
      R"json({"permissions":{"allow":["Bash(ls:*)"]},"hooks":{}})json";
  const auto written = set_server_enabled(kMine, "x", false);
  REQUIRE(written);
  const auto before = rfl::json::read<rfl::Generic>(std::string(kMine))
                          .value()
                          .to_object()
                          .value();
  const auto after =
      rfl::json::read<rfl::Generic>(*written).value().to_object().value();
  for (const std::string key : {"permissions", "hooks"}) {
    REQUIRE(after.get(key));
    CHECK(rfl::json::write(after.get(key).value()) ==
          rfl::json::write(before.get(key).value()));
  }
}

TEST_CASE("set_server_enabled refuses a file that isn't a JSON object",
          "[mcp]") {
  CHECK_FALSE(set_server_enabled("[1,2]", "x", true));
  CHECK_FALSE(set_server_enabled("not json", "x", true));
}

}  // namespace maestro
