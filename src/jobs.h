// SPDX-License-Identifier: BSD-3-Clause

// How many jobs a build runs at once, by the free memory: common.py's
// available_mb() and build_jobs(), in C++.

#ifndef MAESTRO_JOBS_H
#define MAESTRO_JOBS_H

#include <PCH.h>

namespace maestro {

/** Free memory each compile job needs (MB). */
inline constexpr int kJobMemoryMb = 700;
/** The fewest and the most jobs at once on the phone. */
inline constexpr int kMinJobs = 2;
inline constexpr int kMaxJobs = 4;

/**
 * MemAvailable of meminfo (/proc/meminfo, or a file of the tests'), in MB;
 * 0 when it can't be read.
 */
int available_mb(const std::filesystem::path& meminfo = "/proc/meminfo");

/**
 * Compile jobs for free_mb of free memory: Ninja's default of ten let
 * Android's low-memory killer take Termux down mid-build (2026-10-16), so
 * one per kJobMemoryMb, from kMinJobs to kMaxJobs. On the PC, one per
 * thread (threads, or kMaxJobs when unknown).
 */
int build_jobs(bool on_pc, int free_mb, unsigned threads);

}  // namespace maestro

#endif  // MAESTRO_JOBS_H
