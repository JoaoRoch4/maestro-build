// SPDX-License-Identifier: BSD-3-Clause

#include "mcpcatalog.h"

#include <PCH.h>

namespace maestro {

namespace {

// The settings keys Claude Code reads for a project's .mcp.json servers.
constexpr std::string_view kEnabledKey = "enabledMcpjsonServers";
constexpr std::string_view kDisabledKey = "disabledMcpjsonServers";
constexpr std::string_view kEnableAllKey = "enableAllProjectMcpServers";

// The strings of a JSON array member; nothing when absent or not strings.
std::vector<std::string> catalog_strings(const rfl::Generic::Object& object,
                                         std::string_view key) {
  std::vector<std::string> out;
  const auto member = object.get(std::string(key));
  if (!member) return out;
  const auto array = member->to_array();
  if (!array) return out;
  for (const rfl::Generic& item : *array) {
    if (const auto text = item.to_string()) out.push_back(*text);
  }
  return out;
}

// A string member, or empty.
std::string catalog_string(const rfl::Generic::Object& object,
                           std::string_view key) {
  const auto member = object.get(std::string(key));
  if (!member) return {};
  return member->to_string().value_or(std::string());
}

// A JSON text's top object, or nothing.
std::optional<rfl::Generic::Object> catalog_object(std::string_view text) {
  const auto read = rfl::json::read<rfl::Generic>(std::string(text));
  if (!read) return std::nullopt;
  const auto object = read->to_object();
  if (!object) return std::nullopt;
  return *object;
}

// One server's spec from its .mcp.json object.
McpServerSpec catalog_spec(const std::string& name,
                           const rfl::Generic::Object& server) {
  McpServerSpec spec;
  spec.name = name;
  spec.transport = catalog_string(server, "type");
  if (spec.transport.empty()) spec.transport = "stdio";
  spec.url = catalog_string(server, "url");
  if (std::string command = catalog_string(server, "command");
      !command.empty()) {
    spec.command.push_back(std::move(command));
  }
  std::ranges::move(catalog_strings(server, "args"),
                    std::back_inserter(spec.command));
  if (const auto env = server.get("env")) {
    if (const auto variables = env->to_object()) {
      for (const auto& [key, value] : *variables) {
        spec.env[key] = value.to_string().value_or(std::string());
        spec.env_names.push_back(key);
      }
    }
  }
  std::ranges::sort(spec.env_names);
  return spec;
}

// list as a JSON array of strings.
rfl::Generic catalog_array(const std::vector<std::string>& list) {
  rfl::Generic::Array array;
  array.reserve(list.size());
  for (const std::string& item : list) array.emplace_back(item);
  return rfl::Generic(std::move(array));
}

// Sets key to value, in place when it is there (the file's order stays).
void catalog_set(rfl::Generic::Object& object, std::string_view key,
                 rfl::Generic value) {
  const std::string name(key);
  if (object.get(name)) {
    object.at(name) = std::move(value);
    return;
  }
  object.insert(name, std::move(value));
}

}  // namespace

std::string address_of(const McpServerSpec& spec) {
  if (spec.command.empty()) return spec.url;
  std::string joined;
  for (const std::string& part : spec.command) {
    joined += (joined.empty() ? "" : " ") + part;
  }
  return joined;
}

std::expected<std::vector<McpServerSpec>, std::string> read_mcp_json(
    std::string_view text) {
  const std::optional<rfl::Generic::Object> top = catalog_object(text);
  if (!top) return std::unexpected("not a JSON object");
  const auto servers = top->get("mcpServers");
  if (!servers) return std::unexpected("no mcpServers");
  const auto named = servers->to_object();
  if (!named) return std::unexpected("mcpServers is not an object");
  std::vector<McpServerSpec> specs;
  for (const auto& [name, server] : *named) {
    const auto fields = server.to_object();
    if (!fields) {
      return std::unexpected(std::format("server {} is not an object", name));
    }
    specs.push_back(catalog_spec(name, *fields));
  }
  std::ranges::sort(specs, {}, &McpServerSpec::name);
  return specs;
}

McpState state_of(std::string_view name,
                  std::span<const std::string> settings) {
  bool approved = false;
  for (const std::string& text : settings) {
    const std::optional<rfl::Generic::Object> object = catalog_object(text);
    if (!object) continue;
    if (std::ranges::contains(catalog_strings(*object, kDisabledKey), name)) {
      return McpOff{};
    }
    const auto all = object->get(std::string(kEnableAllKey));
    approved =
        approved ||
        std::ranges::contains(catalog_strings(*object, kEnabledKey), name) ||
        (all && all->to_bool().value_or(false));
  }
  if (approved) return McpOn{};
  return McpPending{};
}

std::string claude_slug(const std::filesystem::path& path) {
  std::string slug = path.string();
  std::ranges::replace_if(
      slug, [](unsigned char c) { return std::isalnum(c) == 0; }, '-');
  return slug;
}

std::expected<std::string, std::string> set_server_enabled(
    std::string_view local, std::string_view name, bool on) {
  std::optional<rfl::Generic::Object> object =
      local.empty() ? std::optional(rfl::Generic::Object())
                    : catalog_object(local);
  if (!object)
    return std::unexpected("settings.local.json is not a JSON object");
  const std::string server(name);
  std::vector<std::string> enabled = catalog_strings(*object, kEnabledKey);
  std::vector<std::string> disabled = catalog_strings(*object, kDisabledKey);
  std::erase(enabled, server);
  std::erase(disabled, server);
  (on ? enabled : disabled).push_back(server);
  catalog_set(*object, kEnabledKey, catalog_array(enabled));
  catalog_set(*object, kDisabledKey, catalog_array(disabled));
  return rfl::json::write(rfl::Generic(std::move(*object)));
}

}  // namespace maestro
