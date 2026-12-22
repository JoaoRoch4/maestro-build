// SPDX-License-Identifier: BSD-3-Clause
#ifndef MAESTRO_MCPCATALOG_H
#define MAESTRO_MCPCATALOG_H

#include <PCH.h>

// The MCP catalog's pure part (the user, 2026-12-22: "termina o mcp do
// maestro com interface"; docs/superpowers/specs/2026-12-22-aba-mcp-
// design.md): no file, no process, so the same code builds into maestro,
// its tests and the WebAssembly module (wasm/).

namespace maestro {

/** One server of a project's .mcp.json (or a plugin's). */
struct McpServerSpec {
  std::string name;
  /** "stdio" or "http": .mcp.json's type; absent means stdio. */
  std::string transport;
  /** stdio: the command, then its args. */
  std::vector<std::string> command;
  /** http: where it listens. */
  std::string url;
  /** The env's names, sorted: what a screen may print. */
  std::vector<std::string> env_names;
  /** The env itself; a value is only ever shown masked (varmask.h). */
  std::map<std::string, std::string> env;

  bool operator==(const McpServerSpec&) const = default;
};

/** The command and its args joined by spaces, or the url. */
[[nodiscard]] std::string address_of(const McpServerSpec& spec);

/**
 * The servers of a .mcp.json's text, sorted by name; the error says why
 * the text is no .mcp.json (not JSON, no mcpServers object).
 */
[[nodiscard]] std::expected<std::vector<McpServerSpec>, std::string>
read_mcp_json(std::string_view text);

/** Approved: Claude Code connects it. */
struct McpOn {
  bool operator==(const McpOn&) const = default;
};
/** Rejected (disabledMcpjsonServers): never connected. */
struct McpOff {
  bool operator==(const McpOff&) const = default;
};
/** In no list: Claude Code asks before connecting it. */
struct McpPending {
  bool operator==(const McpPending&) const = default;
};
using McpState = std::variant<McpOn, McpOff, McpPending>;

/**
 * A .mcp.json server's state from the text of every settings file that
 * exists (the user's, the project's, the local one), in any order, as
 * Claude Code decides it: a rejection in any file wins over
 * enabledMcpjsonServers and enableAllProjectMcpServers. A file that isn't
 * JSON says nothing.
 */
[[nodiscard]] McpState state_of(std::string_view name,
                                std::span<const std::string> settings);

/**
 * The folder name Claude Code gives a path in its caches
 * (`~/.cache/claude-cli-nodejs/<slug>/`): every char outside [A-Za-z0-9]
 * becomes '-'.
 */
[[nodiscard]] std::string claude_slug(const std::filesystem::path& path);

/**
 * settings.local.json's new text with name approved (on) or rejected
 * (off): it moves between enabledMcpjsonServers and disabledMcpjsonServers
 * and every other key stays. local is the file's text, empty when there is
 * none; the error says why it can't be edited (not a JSON object).
 */
[[nodiscard]] std::expected<std::string, std::string> set_server_enabled(
    std::string_view local, std::string_view name, bool on);

}  // namespace maestro

#endif  // MAESTRO_MCPCATALOG_H
