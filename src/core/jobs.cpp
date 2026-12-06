// SPDX-License-Identifier: BSD-3-Clause

#include "jobs.h"

#include <PCH.h>

namespace maestro {

int available_mb(const std::filesystem::path& meminfo) {
  std::ifstream in(meminfo);
  std::string line;
  while (std::getline(in, line)) {
    constexpr std::string_view kKey = "MemAvailable:";
    if (!line.starts_with(kKey)) continue;
    // "MemAvailable:   1234567 kB".
    std::istringstream fields(line.substr(kKey.size()));
    long long kb = 0;
    if (fields >> kb) return static_cast<int>(kb / 1024);
    return 0;
  }
  return 0;
}

int build_jobs(bool on_pc, int free_mb, unsigned threads) {
  if (on_pc) return threads > 0 ? static_cast<int>(threads) : kMaxJobs;
  return std::clamp(free_mb / kJobMemoryMb, kMinJobs, kMaxJobs);
}

}  // namespace maestro
