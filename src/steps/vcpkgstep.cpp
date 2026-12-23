// SPDX-License-Identifier: BSD-3-Clause

#include "vcpkgstep.h"

#include <PCH.h>

#include "buildcleanup.h"

namespace maestro {

namespace fs = std::filesystem;

namespace {

// A CMake list's items (a;b;c), the empty ones left out.
std::vector<fs::path> cmake_list(std::string_view list) {
  std::vector<fs::path> items;
  for (const auto part : std::views::split(list, ';')) {
    if (!part.empty())
      items.emplace_back(std::string(part.begin(), part.end()));
  }
  return items;
}

// A cache variable that must be there.
std::expected<std::string, std::string> required(
    const std::map<std::string, std::string>& cache, const std::string& name,
    const std::string& preset) {
  const auto found = cache.find(name);
  if (found == cache.end() || found->second.empty()) {
    return std::unexpected(std::format("preset {}: no {}", preset, name));
  }
  return found->second;
}

}  // namespace

VcpkgStep::VcpkgStep(Runner& runner, fs::path root, const Presets& presets,
                     bool on_phone, bool through_native)
    : runner_(runner),
      root_(std::move(root)),
      presets_(presets),
      on_phone_(on_phone),
      through_native_(through_native) {}

std::expected<VcpkgStep::Plan, std::string> VcpkgStep::plan(
    const std::string& preset, const Presets::Env& env) const {
  auto resolved = presets_.resolve(preset, env);
  if (!resolved) return std::unexpected(resolved.error());
  const auto& cache = resolved->cache;
  auto root = presets_.vcpkg_root(preset, env);
  if (!root) return std::unexpected(root.error());
  if (!*root) {
    return std::unexpected(std::format(
        "preset {}: its CMAKE_TOOLCHAIN_FILE is not vcpkg's vcpkg.cmake",
        preset));
  }
  auto triplet = required(cache, "VCPKG_TARGET_TRIPLET", preset);
  if (!triplet) return std::unexpected(triplet.error());
  auto host = required(cache, "VCPKG_HOST_TRIPLET", preset);
  if (!host) return std::unexpected(host.error());
  if (!resolved->binary_dir) {
    return std::unexpected(std::format("preset {}: no binaryDir", preset));
  }
  Plan plan{
      .vcpkg = **root / "vcpkg",
      .root = **root,
      .triplet = *triplet,
      .host_triplet = *host,
      .overlay_triplets = {},
      .overlay_ports = {},
      .environment = resolved->environment,
      .installed = root_ / *resolved->binary_dir / kInstalled,
      .own = root_ / *resolved->binary_dir / kInstalled,
  };
  if (const auto found = cache.find("VCPKG_INSTALLED_DIR");
      found != cache.end() && !found->second.empty()) {
    plan.installed = root_ / found->second;
  }
  // A CMake list: the project's triplets/ and Termux's ~/vcpkg-triplets.
  if (const auto found = cache.find("VCPKG_OVERLAY_TRIPLETS");
      found != cache.end()) {
    plan.overlay_triplets = cmake_list(found->second);
  }
  // The project's own ports (ports/ffmpeg: FFmpeg with NEON assembly).
  if (const auto found = cache.find("VCPKG_OVERLAY_PORTS");
      found != cache.end()) {
    plan.overlay_ports = cmake_list(found->second);
  }
  std::error_code error;
  if (!fs::exists(plan.vcpkg, error)) {
    return std::unexpected(std::format(
        "no vcpkg at {} (Termux's, built from source: vcpkg_bootstrap in "
        "~/.termux_env.sh)",
        plan.vcpkg.string()));
  }
  std::vector<fs::path> folders = plan.overlay_triplets;
  folders.push_back(plan.root / "triplets");
  folders.push_back(plan.root / "triplets" / "community");
  for (const std::string& name : {plan.triplet, plan.host_triplet}) {
    const bool there = std::ranges::any_of(folders, [&](const fs::path& f) {
      std::error_code missing;
      return fs::exists(f / (name + ".cmake"), missing);
    });
    if (!there) {
      std::string overlays;
      for (const fs::path& folder : plan.overlay_triplets) {
        overlays += (overlays.empty() ? "" : ", ") + folder.string();
      }
      return std::unexpected(
          std::format("no vcpkg triplet {}: neither in {} nor among vcpkg's "
                      "own",
                      name, overlays));
    }
  }
  return plan;
}

std::vector<fs::path> VcpkgStep::inputs() const {
  std::vector<fs::path> found;
  std::error_code error;
  for (const std::string_view name : kInputs) {
    if (fs::exists(root_ / name, error)) found.push_back(root_ / name);
  }
  for (const std::string_view name : kFolders) {
    const fs::path folder = root_ / name;
    if (!fs::exists(folder, error)) continue;
    // The folder too: its date changes when a file in it is removed.
    std::vector<fs::path> inside = {folder};
    for (fs::recursive_directory_iterator entry(folder, error), end;
         !error && entry != end; entry.increment(error)) {
      inside.push_back(entry->path());
    }
    std::ranges::sort(inside.begin() + 1, inside.end());
    found.insert(found.end(), inside.begin(), inside.end());
  }
  return found;
}

bool VcpkgStep::current(const Plan& plan) const {
  std::error_code error;
  const fs::path stamp = plan.installed / kStamp;
  const fs::file_time_type made = fs::last_write_time(stamp, error);
  if (error) return false;
  return std::ranges::all_of(inputs(), [&made](const fs::path& input) {
    std::error_code gone;
    const fs::file_time_type changed = fs::last_write_time(input, gone);
    return gone || changed <= made;
  });
}

std::vector<fs::path> VcpkgStep::copies(const Plan& plan,
                                        const Presets::Env& env) const {
  if (plan.installed == plan.own) return {};
  std::set<fs::path> found;
  for (const std::string& name : presets_.names()) {
    const auto other = presets_.resolve(name, env);
    if (!other || !other->binary_dir) continue;
    const auto dir = other->cache.find("VCPKG_INSTALLED_DIR");
    if (dir == other->cache.end() || root_ / dir->second != plan.installed) {
      continue;
    }
    const fs::path copy = root_ / *other->binary_dir / kInstalled;
    std::error_code error;
    if (copy != plan.installed && fs::is_directory(copy, error)) {
      found.insert(copy);
    }
  }
  return {found.begin(), found.end()};
}

void VcpkgStep::adopt(const Plan& plan, std::ostream& out) {
  std::error_code error;
  if (plan.installed == plan.own || fs::exists(plan.installed, error) ||
      !fs::is_directory(plan.own, error)) {
    return;
  }
  fs::create_directories(plan.installed.parent_path(), error);
  fs::rename(plan.own, plan.installed, error);
  // A failure (another disk) only means an install from the archives.
  if (!error) {
    out << std::format("\nvcpkg: {} is {} now, one for every build\n",
                       plan.own.string(), plan.installed.string());
  }
}

void VcpkgStep::drop_copies(const Plan& plan, const Presets::Env& env,
                            std::ostream& out) const {
  for (const fs::path& copy : copies(plan, env)) {
    const std::uintmax_t bytes = BuildCleanup::size_of(copy);
    std::error_code error;
    fs::remove_all(copy, error);
    out << (error ? std::format("vcpkg: could not remove {}: {}\n",
                                copy.string(), error.message())
                  : std::format("vcpkg: removed {} ({:.0f} MB): the "
                                "libraries are in {}\n",
                                copy.string(), static_cast<double>(bytes) / 1e6,
                                plan.installed.string()));
  }
}

std::vector<std::string> VcpkgStep::command(const Plan& plan, int jobs) const {
  std::vector<std::string> argv;
  if (through_native_) argv.emplace_back("native");
  argv.emplace_back("env");
  if (on_phone_) argv.emplace_back(kTermuxPath);
  for (const auto& [name, value] : plan.environment) {
    argv.push_back(std::format("{}={}", name, value));
  }
  // vcpkg builds nproc + 1 jobs at once (9 on the phone): as many as the
  // build's, for the memory (Android's low-memory killer).
  argv.push_back(std::format("VCPKG_MAX_CONCURRENCY={}", jobs));
  argv.insert(
      argv.end(),
      {plan.vcpkg.string(), "install", "--vcpkg-root=" + plan.root.string(),
       "--triplet=" + plan.triplet, "--host-triplet=" + plan.host_triplet});
  for (const fs::path& folder : plan.overlay_triplets) {
    argv.push_back("--overlay-triplets=" + folder.string());
  }
  for (const fs::path& folder : plan.overlay_ports) {
    argv.push_back("--overlay-ports=" + folder.string());
  }
  argv.insert(argv.end(),
              {"--x-wait-for-lock",
               // Each port's buildtrees/ and packages/ emptied once it is
               // installed, restored from the binary cache too (1.4 GB of
               // packages/ for android-max, 2026-12-04); downloads/ stays,
               // and a port that fails keeps its logs.
               "--clean-buildtrees-after-build", "--clean-packages-after-build",
               "--x-install-root=" + plan.installed.string()});
  return argv;
}

int VcpkgStep::run(const std::string& preset, const Presets::Env& env, int jobs,
                   std::ostream& out) {
  std::error_code error;
  if (!fs::exists(root_ / "vcpkg.json", error)) return 0;
  auto planned = plan(preset, env);
  if (!planned) {
    out << std::format("\nmaestro: {}\n", planned.error()) << std::flush;
    return 1;
  }
  adopt(*planned, out);
  if (current(*planned)) {
    drop_copies(*planned, env, out);
    out << "\n==> vcpkg: installed (the manifests, the presets, ports/ and "
           "triplets/ unchanged since)\n"
        << std::flush;
    return 0;
  }
  const std::string name = std::format("vcpkg ({})", planned->triplet);
  out << std::format("\n==> {}\n", name) << std::flush;
  const auto began = std::chrono::steady_clock::now();
  auto code = runner_.run(command(*planned, jobs));
  const std::chrono::duration<double> took =
      std::chrono::steady_clock::now() - began;
  if (!code || *code != 0) {
    out << std::format("\nmaestro: vcpkg install failed ({})\n",
                       code ? "see the output above" : code.error())
        << std::flush;
    return 1;
  }
  out << std::format("==> {}: {:.1f} s\n", name, took.count());
  // The stamp: a new empty file, or the old one touched.
  const fs::path stamp = planned->installed / kStamp;
  fs::create_directories(planned->installed, error);
  std::ofstream(stamp, std::ios::app).close();
  fs::last_write_time(stamp, fs::file_time_type::clock::now(), error);
  drop_copies(*planned, env, out);
  return 0;
}

}  // namespace maestro
