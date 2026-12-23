// SPDX-License-Identifier: BSD-3-Clause

#include "presets.h"

#include <PCH.h>

namespace maestro {

namespace fs = std::filesystem;

// CMakePresets.json's shape as rfl reads it, in a named namespace: in an
// anonymous one, clang warns about rfl's conversions of these types
// (-Wundefined-internal).
namespace presets_file {

// A cache variable as a preset may write it: a string, a bool, or an object
// with its type and value.
struct TypedValue {
  std::optional<std::string> type;
  std::variant<bool, std::string> value;
};
using CacheValue = std::variant<bool, std::string, TypedValue>;

// What maestro reads of a configure preset; every other field is skipped.
struct ConfigurePreset {
  std::string name;
  std::optional<std::variant<std::string, std::vector<std::string>>> inherits;
  std::optional<std::map<std::string, CacheValue>> cacheVariables;
  // A null value unsets a parent's: kept as an empty string here.
  std::optional<std::map<std::string, std::optional<std::string>>> environment;
  std::optional<std::string> binaryDir;
};

struct PresetsFile {
  std::vector<ConfigurePreset> configurePresets;
};

}  // namespace presets_file

namespace {

using presets_file::CacheValue;
using presets_file::TypedValue;

std::string text_of(const std::variant<bool, std::string>& value) {
  if (const bool* flag = std::get_if<bool>(&value)) return *flag ? "ON" : "OFF";
  return std::get<std::string>(value);
}

std::string text_of(const CacheValue& value) {
  if (const auto* typed = std::get_if<TypedValue>(&value)) {
    return text_of(typed->value);
  }
  if (const bool* flag = std::get_if<bool>(&value)) return *flag ? "ON" : "OFF";
  return std::get<std::string>(value);
}

// $env{NAME} and ${sourceDir} as CMake expands them (targets.py's expand()).
std::string expand(std::string_view value, const fs::path& root,
                   const Presets::Env& env) {
  constexpr std::string_view kEnv = "$env{";
  constexpr std::string_view kSource = "${sourceDir}";
  std::string result;
  std::size_t at = 0;
  while (at < value.size()) {
    if (value.substr(at).starts_with(kEnv)) {
      const std::size_t close = value.find('}', at + kEnv.size());
      if (close != std::string_view::npos) {
        const std::string name(
            value.substr(at + kEnv.size(), close - at - kEnv.size()));
        result += env(name).value_or("");
        at = close + 1;
        continue;
      }
    }
    if (value.substr(at).starts_with(kSource)) {
      result += root.string();
      at += kSource.size();
      continue;
    }
    result += value[at++];
  }
  return result;
}

}  // namespace

Presets::Presets(std::map<std::string, Preset> presets, fs::path root)
    : presets_(std::move(presets)), root_(std::move(root)) {}

std::expected<Presets, std::string> Presets::read(const fs::path& root) {
  const fs::path file = root / "CMakePresets.json";
  std::ifstream in(file, std::ios::binary);
  if (!in) {
    return std::unexpected(std::format("can't read {}", file.string()));
  }
  const std::string json{std::istreambuf_iterator<char>(in), {}};
  return parse(json, root);
}

std::expected<Presets, std::string> Presets::parse(std::string_view json,
                                                   fs::path root) {
  auto file = rfl::json::read<presets_file::PresetsFile>(std::string(json));
  if (!file) {
    return std::unexpected(
        std::format("CMakePresets.json: {}", file.error().what()));
  }
  std::map<std::string, Preset> presets;
  for (const presets_file::ConfigurePreset& found : file->configurePresets) {
    Preset preset;
    if (found.inherits) {
      if (const auto* one = std::get_if<std::string>(&*found.inherits)) {
        preset.inherits = {*one};
      } else {
        preset.inherits = std::get<std::vector<std::string>>(*found.inherits);
      }
    }
    if (found.cacheVariables) {
      for (const auto& [name, value] : *found.cacheVariables) {
        preset.variables[name] = text_of(value);
      }
    }
    if (found.environment) {
      for (const auto& [name, value] : *found.environment) {
        preset.environment[name] = value.value_or("");
      }
    }
    preset.binary_dir = found.binaryDir;
    presets[found.name] = std::move(preset);
  }
  return Presets(std::move(presets), std::move(root));
}

std::expected<Presets::Preset, std::string> Presets::merged(
    const std::string& name, int depth) const {
  // CMake refuses a cycle; this stops one instead of recursing forever.
  if (depth > 32) {
    return std::unexpected(
        std::format("CMakePresets.json: {} inherits in a cycle", name));
  }
  const auto found = presets_.find(name);
  if (found == presets_.end()) {
    return std::unexpected(
        std::format("CMakePresets.json has no configure preset '{}'", name));
  }
  Preset result;
  for (const std::string& parent : found->second.inherits) {
    auto inherited = merged(parent, depth + 1);
    if (!inherited) return inherited;
    for (auto& [key, value] : inherited->variables) {
      result.variables[key] = std::move(value);
    }
    for (auto& [key, value] : inherited->environment) {
      result.environment[key] = std::move(value);
    }
    if (inherited->binary_dir) result.binary_dir = inherited->binary_dir;
  }
  const Preset& own = found->second;
  for (const auto& [key, value] : own.variables) result.variables[key] = value;
  for (const auto& [key, value] : own.environment) {
    result.environment[key] = value;
  }
  if (own.binary_dir) result.binary_dir = own.binary_dir;
  return result;
}

std::vector<std::string> Presets::names() const {
  std::vector<std::string> names;
  names.reserve(presets_.size());
  for (const auto& [name, preset] : presets_) names.push_back(name);
  return names;
}

std::expected<Presets::Resolved, std::string> Presets::resolve(
    const std::string& preset, const Env& env) const {
  auto found = merged(preset, 0);
  if (!found) return std::unexpected(found.error());
  Resolved resolved;
  for (const auto& [key, value] : found->variables) {
    resolved.cache[key] = expand(value, root_, env);
  }
  for (const auto& [key, value] : found->environment) {
    resolved.environment[key] = expand(value, root_, env);
  }
  if (found->binary_dir) {
    resolved.binary_dir = fs::path(expand(*found->binary_dir, root_, env));
  }
  return resolved;
}

std::expected<std::map<std::string, std::string>, std::string>
Presets::cache_variables(const std::string& preset, const Env& env) const {
  auto resolved = resolve(preset, env);
  if (!resolved) return std::unexpected(resolved.error());
  return std::move(resolved->cache);
}

std::expected<std::optional<fs::path>, std::string> Presets::vcpkg_root(
    const std::string& preset, const Env& env) const {
  auto variables = cache_variables(preset, env);
  if (!variables) return std::unexpected(variables.error());
  const auto toolchain = variables->find("CMAKE_TOOLCHAIN_FILE");
  if (toolchain == variables->end() ||
      !toolchain->second.ends_with("vcpkg.cmake")) {
    return std::nullopt;
  }
  // <vcpkg>/scripts/buildsystems/vcpkg.cmake: three folders up.
  return fs::path(toolchain->second).parent_path().parent_path().parent_path();
}

std::optional<std::string> Presets::process_env(const std::string& name) {
  const char* value = std::getenv(name.c_str());
  if (value == nullptr) return std::nullopt;
  return value;
}

}  // namespace maestro
