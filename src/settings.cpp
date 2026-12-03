// SPDX-License-Identifier: BSD-3-Clause

#include "settings.h"

#include <format>
#include <fstream>
#include <iterator>
#include <rfl/DefaultIfMissing.hpp>
#include <rfl/yaml.hpp>
#include <system_error>

namespace maestro {

namespace {

// A struct from a YAML file: its defaults when there is no file, the fields
// missing from it too.
template <typename T>
std::expected<T, std::string> load_yaml(const std::filesystem::path& file) {
  std::error_code error;
  if (!std::filesystem::exists(file, error)) return T{};
  std::ifstream in(file, std::ios::binary);
  if (!in) return std::unexpected(std::format("can't read {}", file.string()));
  const std::string text{std::istreambuf_iterator<char>(in),
                         std::istreambuf_iterator<char>()};
  auto read = rfl::yaml::read<T, rfl::DefaultIfMissing>(text);
  if (!read) {
    return std::unexpected(
        std::format("{}: {}", file.string(), read.error().what()));
  }
  return *read;
}

// Writes value whole: a new file renamed over the old one.
template <typename T>
std::optional<std::string> save_yaml(const std::filesystem::path& file,
                                     const T& value) {
  std::filesystem::path temporary = file;
  temporary += ".new";
  {
    std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
    out << rfl::yaml::write(value) << '\n';
    if (!out) return std::format("can't write {}", temporary.string());
  }
  std::error_code error;
  std::filesystem::rename(temporary, file, error);
  if (error) {
    return std::format("can't replace {}: {}", file.string(), error.message());
  }
  return std::nullopt;
}

}  // namespace

std::expected<Settings, std::string> load_settings(
    const std::filesystem::path& file) {
  return load_yaml<Settings>(file);
}

std::optional<std::string> save_settings(const std::filesystem::path& file,
                                         const Settings& settings) {
  return save_yaml(file, settings);
}

std::expected<Config, std::string> load_config(
    const std::filesystem::path& file) {
  return load_yaml<Config>(file);
}

std::optional<std::string> save_config(const std::filesystem::path& file,
                                       const Config& config) {
  std::error_code error;
  std::filesystem::create_directories(file.parent_path(), error);
  if (error) {
    return std::format("can't create {}: {}", file.parent_path().string(),
                       error.message());
  }
  return save_yaml(file, config);
}

}  // namespace maestro
