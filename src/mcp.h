// SPDX-License-Identifier: BSD-3-Clause

// `maestro mcp`: maestro's own MCP server (the user, 2026-12-05: "faz igual
// no owlview e um mcp extra no programa em si mas também um sem o
// programa"). This is the one in the program; maestromcp/ is the one
// without it. JSON-RPC 2.0 over stdio, a message per line, its JSON
// reflect-cpp's (no library of its own, docs/design.md).

#ifndef MAESTRO_MCP_H
#define MAESTRO_MCP_H

#include <PCH.h>

#include "maestrobase.h"
#include "process.h"

namespace maestro {

/** What a tool answered: its text, and whether it failed or refused. */
struct ToolAnswer {
  std::string text;
  bool error = false;

  bool operator==(const ToolAnswer&) const = default;
};

/**
 * The server: each tool runs maestro itself (`self`) through the Runner,
 * with the words a person would type, so the rules (check(), the presets,
 * the boost, the refusals) are the program's own and the tests fake every
 * call. A build always goes with -B: the call returns once the worker runs,
 * and `log` follows it. The tests run detached, their output in
 * `logs/mcp-test.log`.
 */
class McpServer : public MaestroBase {
 public:
  /**
   * enter_project goes to the project (the cwd from then on) and says
   * which, or why there is none; it runs before every tool that reads the
   * project's files, so a `project` call takes effect at once.
   */
  using EnterProject =
      std::function<std::expected<std::filesystem::path, std::string>()>;

  /** The file `test` writes, in the project's logs/. */
  static constexpr std::string_view kTestLog = "mcp-test.log";
  /** The most lines `log` returns at once. */
  static constexpr int kMaxLines = 400;

  McpServer(Runner& runner, std::filesystem::path self,
            EnterProject enter_project);

  /**
   * Answers messages from in, a line each, through send (a reply with its
   * newline) until in ends. 0. send is not std::cout: maestro's own lines
   * (a project remembered the first time) would land in the protocol.
   */
  int serve(std::istream& in,
            const std::function<void(std::string_view)>& send);

  /**
   * One JSON-RPC message's reply, or nullopt for a notification (no id),
   * which gets none.
   */
  [[nodiscard]] std::optional<std::string> handle(std::string_view line);

  /** A tool by name, its arguments as a JSON object (or empty). */
  ToolAnswer call(std::string_view name, std::string_view arguments);

 private:
  ToolAnswer self_run(std::vector<std::string> words);
  ToolAnswer build(std::vector<std::string> args);
  ToolAnswer again();
  ToolAnswer log(std::string_view arguments);
  ToolAnswer test(std::string_view arguments);
  ToolAnswer project(std::string_view arguments);
  ToolAnswer status();

  Runner& runner_;
  std::filesystem::path self_;
  EnterProject enter_project_;
};

/**
 * The part of a log from byte offset on, at most `lines` of its last
 * lines, and the offset to read from next time (its size): `maestro tail`
 * without a terminal. offset 0, or one past the end (a new log took its
 * name), reads the last lines.
 */
struct LogPart {
  std::vector<std::string> lines;
  std::size_t skipped = 0;
  std::size_t next_offset = 0;

  bool operator==(const LogPart&) const = default;
};
LogPart read_log_part(const std::filesystem::path& log, std::size_t offset,
                      int lines);

/** Whether the worker of the run whose log this is still runs. */
bool run_alive(const std::filesystem::path& log);

}  // namespace maestro

#endif  // MAESTRO_MCP_H
