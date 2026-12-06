// SPDX-License-Identifier: BSD-3-Clause

#include "lintstep.h"

#include <PCH.h>

#include "cppchecks.h"
#include "jobs.h"

namespace maestro {

namespace fs = std::filesystem;

namespace {

// The step's header, and its time when the body says it went well.
template <typename Body>
bool step(std::ostream& out, std::string_view name, Body body) {
  out << std::format("\n==> {}\n", name) << std::flush;
  const auto began = std::chrono::steady_clock::now();
  const bool ok = body();
  if (ok) {
    const std::chrono::duration<double> took =
        std::chrono::steady_clock::now() - began;
    out << std::format("==> {}: {:.1f} s\n", name, took.count());
  }
  out << std::flush;
  return ok;
}

int shown(Runner& runner, const std::vector<std::string>& argv,
          std::ostream& out) {
  const auto code =
      runner.stream(argv, [&out](std::string_view line) { out << line; });
  if (!code) {
    out << std::format("({})\n", code.error());
    return 127;
  }
  return *code;
}

}  // namespace

LintStep::LintStep(Runner& runner, fs::path root, std::string build_dir,
                   fs::path termux_home)
    : runner_(runner),
      root_(std::move(root)),
      build_dir_(std::move(build_dir)),
      termux_home_(std::move(termux_home)) {}

bool LintStep::run(const LintRequest& request, std::ostream& out) {
  if (!request.check && request.outputs.empty() && !request.doc) return true;
  if (!fs::exists(root_ / build_dir_ / "compile_commands.json")) {
    out << std::format(
               "\nmaestro: no {}/compile_commands.json: build it first "
               "(without --check-only)\n",
               build_dir_)
        << std::flush;
    return false;
  }
  std::vector<std::string> failed;
  // A project with QML has its lint settings at the root (.qmllint.ini).
  if (request.check && request.qml && fs::exists(root_ / ".qmllint.ini")) {
    if (!step(out, "qmllint", [&] {
          // The target fails on any warning; -k 0 lints every module, and
          // cmake/qmllint_check.py decides (the "can be shadowed" notes
          // go through).
          // Its exit doesn't count: the script below reads the JSON.
          static_cast<void>(runner_.capture(
              {"timeout", "1800", "cmake", "--build", build_dir_, "--target",
               "all_qmllint_json", "--", "-k", "0"}));
          return shown(runner_,
                       {"python3", "cmake/qmllint_check.py", build_dir_, "."},
                       out) == 0;
        })) {
      failed.emplace_back("qmllint");
    }
  }
  if (request.check || !request.outputs.empty()) {
    bool stopped = false;
    const bool ok =
        step(out, request.check ? "C++ checks" : "C++ outputs", [&] {
          auto sources =
              CheckSources::read(root_ / build_dir_, root_, termux_home_);
          if (!sources) {
            out << std::format("maestro: {}\n", sources.error());
            return false;
          }
          if (sources->entries().empty()) {
            out << std::format("maestro: no source of {} in {}\n",
                               sources->src(), sources->database());
            return false;
          }
          const int free_mb = available_mb();
          const int jobs = request.jobs.value_or(check_jobs(free_mb));
          const std::optional<int> found =
              CppChecks(runner_, std::move(*sources), request.check,
                        request.outputs, request.only, request.only_checks)
                  .run(jobs, free_mb, out);
          stopped = !found;
          return found.value_or(1) == 0;
        });
    if (stopped) return false;
    if (!ok) failed.emplace_back("the C++ checks");
  }
  if (request.doc) {
    const fs::path doc = fs::absolute(root_ / build_dir_ / "doc");
    std::error_code error;
    fs::create_directories(doc, error);
    if (!step(out, "doc (Doxygen)", [&] {
          const int code = shown(
              runner_,
              {"env", "DOC_OUT=" + doc.string(), "doxygen", "Doxyfile"}, out);
          out << std::format("    {}/html/index.html\n", doc.string());
          return code == 0;
        })) {
      failed.emplace_back("Doxygen");
    }
  }
  if (failed.empty()) return true;
  std::string list;
  for (const std::string& what : failed) {
    list += (list.empty() ? "" : " and ") + what;
  }
  out << std::format(
             "\nmaestro: {} found something (above): fix it, or build "
             "without --check\n",
             list)
      << std::flush;
  return false;
}

bool LintStep::pyright(Runner& runner, const fs::path& root,
                       std::ostream& out) {
  if (!fs::exists(root / "pyrightconfig.json")) return true;
  if (!runner.capture({"sh", "-c", "command -v pyright"})
           .value_or(Captured{1, ""})
           .ok()) {
    out << "\n(pyright: none on this side; a run started in the container, "
           "or where pyright is installed, checks the Python)\n"
        << std::flush;
    return true;
  }
  return step(out, "pyright (strict)", [&] {
    if (shown(runner, {"pyright"}, out) == 0) return true;
    out << "\nmaestro: pyright found something (above): fix it, or build "
           "without --check\n";
    return false;
  });
}

}  // namespace maestro
