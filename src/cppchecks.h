// SPDX-License-Identifier: BSD-3-Clause

// The C++ checks (clangd --check, clang-tidy, clang-check --analyze) and
// the readable outputs (--ast, --ir, --asm) of a build, file by file, kept
// between runs (checks/job.py, sources.py, tools.py and cpp.py, in C++).

#ifndef MAESTRO_CPPCHECKS_H
#define MAESTRO_CPPCHECKS_H

#include <PCH.h>

#include "attributes.h"
#include "maestrobase.h"
#include "process.h"

namespace maestro {

/** One check or output for one file. */
struct CheckJob {
  std::string kind; /**< clangd, clang-tidy, clang-check, ast, ir or asm. */
  std::string path;
  std::vector<std::string> command;
  std::string cwd;    /**< Empty: a scratch dir (the analyzer leaves files). */
  std::string output; /**< The file its stdout goes to (ast, ir, asm). */

  bool operator==(const CheckJob&) const = default;
};

/** The readable outputs, in order, with their file's extension. */
inline constexpr std::array<std::pair<std::string_view, std::string_view>, 3>
    kCheckOutputs = {{{"ast", ".txt"}, {"ir", ".ll"}, {"asm", ".s"}}};

/** A command line split as a POSIX shell does (shlex.split). */
std::vector<std::string> shell_split(std::string_view line);

/**
 * A compile database entry's command less its launcher (ccache), -c, -o
 * <object> and the dependency file flags: what the outputs reuse.
 */
std::vector<std::string> without_output(std::vector<std::string> args);

/** The project's own sources in a build's compile database. */
class CheckSources : public MaestroBase {
 public:
  /**
   * build_dir's database (clangd's, `<build>/clangd/`, when the build made
   * it: CMake's lists only the unity blocks), the project at source_dir;
   * termux_home: where a ~/llvm-<major> of the build's compiler would be.
   * Real paths: a build configured through another way to this folder
   * names its files by that one.
   */
  [[nodiscard]] static std::expected<CheckSources, std::string> read(
      const std::filesystem::path& build_dir,
      const std::filesystem::path& source_dir,
      const std::filesystem::path& termux_home);

  /** The sources of src/ in the database, with their entry's directory. */
  const std::map<std::string, std::pair<std::string, std::vector<std::string>>>&
  entries() const {
    return entries_;
  }
  [[nodiscard]] const std::vector<std::string>& headers() const
      MAESTRO_LIFETIMEBOUND {
    return headers_;
  }
  [[nodiscard]] const std::string& build_dir() const MAESTRO_LIFETIMEBOUND {
    return build_dir_;
  }
  [[nodiscard]] const std::string& src() const MAESTRO_LIFETIMEBOUND {
    return src_;
  }
  [[nodiscard]] const std::string& database() const MAESTRO_LIFETIMEBOUND {
    return database_;
  }
  /** A clang tool by the build's compiler: ~/llvm-<major>'s, or PATH's. */
  std::string tool(std::string_view name) const;
  std::string rel(const std::string& path) const;
  /** The project headers path includes, followed through theirs. */
  std::set<std::string> includes(const std::string& path);
  /** What a result depends on, as one hash. */
  std::string key(const CheckJob& job);
  /** Every check (with check) and output asked, file by file. */
  std::vector<CheckJob> jobs(bool check,
                             const std::vector<std::string>& outputs) const;
  /** What a job found, as lines; empty when it found nothing. */
  std::vector<std::string> findings(const std::string& kind, int code,
                                    const std::string& printed) const;

 private:
  CheckSources() = default;
  void follow(const std::string& path, std::set<std::string>& seen);

  std::string build_dir_;
  std::string source_dir_;
  std::string src_;
  std::string clangd_dir_;
  std::string database_;
  std::string llvm_bin_;
  std::map<std::string, std::pair<std::string, std::vector<std::string>>>
      entries_;
  std::vector<std::string> headers_;
  std::vector<std::string> configs_;
  std::map<std::string, std::vector<std::string>> includes_;
};

/** Files checked at once for the free memory: 1 to kCheckJobs. */
int check_jobs(int free_mb);
inline constexpr int kCheckJobs = 3;

/**
 * The checks and outputs of one build, `jobs` files at once (std::jthread).
 * Each result is kept in `<build>/lint/state.json` under a key of what it
 * depends on, saved as it comes: what didn't change isn't run again, and a
 * run killed midway (lmkd) keeps what was done.
 */
class CppChecks : public MaestroBase {
 public:
  /**
   * only (parts of a path) narrows the outputs, and the checks too with
   * only_checks (--check-only). runner runs the tools (from several
   * threads: it must allow that).
   */
  CppChecks(Runner& runner, CheckSources sources, bool check,
            std::vector<std::string> outputs, std::vector<std::string> only,
            bool only_checks);

  /**
   * Runs what isn't kept and prints the findings; how many there were, or
   * nullopt when the run was stopped (a tool ended by a signal).
   */
  std::optional<int> run(int jobs, int free_mb, std::ostream& out);

 private:
  struct Kept {
    std::string key;
    std::vector<std::string> found;
  };
  bool wanted(const CheckJob& job) const;
  void save();
  /** Runs one job: its exit code and what it printed. */
  std::pair<int, std::string> one(const CheckJob& job);

  Runner& runner_;
  CheckSources sources_;
  bool check_;
  std::vector<std::string> outputs_;
  std::vector<std::string> only_;
  bool only_checks_;
  std::filesystem::path state_path_;
  std::map<std::string, Kept> state_;
};

}  // namespace maestro

#endif  // MAESTRO_CPPCHECKS_H
