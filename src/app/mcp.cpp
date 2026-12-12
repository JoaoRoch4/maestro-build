// SPDX-License-Identifier: BSD-3-Clause

#include "mcp.h"

#include <PCH.h>

#include "commands.h"
#include "options.h"
#include "runs.h"
#include "settings.h"

namespace maestro {

namespace fs = std::filesystem;

namespace {

constexpr std::string_view kProtocol = "2025-06-18";
constexpr std::string_view kVersion = "0.1.0";
// JSON-RPC's error codes.
constexpr int kParseError = -32700;
constexpr int kInvalidRequest = -32600;
constexpr int kMethodNotFound = -32601;
constexpr int kInvalidParams = -32602;
constexpr int kDefaultLines = 60;

constexpr std::string_view kInstructions =
    "maestro, the program itself (JoaoRoch4/maestro-build): it builds, "
    "signs and installs the remembered project's APK (OwlView). Each tool "
    "runs maestro with the words a person would type, so its own rules "
    "decide. Before a build, ask maestro-standalone's phone_status: one "
    "heavy job at a time, none when the phone is hot. A build returns once "
    "its worker runs; follow it with log (pass next_offset back). Tests run "
    "in the cloud by default (OwlView's rule: the phone is slow and heats "
    "up). Never uninstall the app, sign with the debug key, or push: those "
    "are the user's calls.";

// The tools and their input schemas, as MCP's tools/list wants them, on one
// line: the stdio transport ends a message at its newline (the raw string
// over ten lines cut the reply, and no tool loaded, 2026-12-12).
constexpr std::string_view kTools =
    "["
    R"({"name":"status","description":"The project maestro builds, its last build's words, the newest run log and whether its worker still runs.","inputSchema":{"type":"object","properties":{}},"annotations":{"readOnlyHint":true}},)"
    R"({"name":"build","description":"A build in the background (maestro B <args> -B): the build's options as you'd type them, e.g. [\"-x\"], [\"-D\"], [\"-xC\"], [\"-A\"], [\"-g\"]. maestro checks them; it returns once the worker runs.","inputSchema":{"type":"object","properties":{"args":{"type":"array","items":{"type":"string"}}},"required":["args"]}},)"
    R"({"name":"again","description":"This project's last build again (its words from .maestro.yaml), in the background like build.","inputSchema":{"type":"object","properties":{}}},)"
    R"({"name":"log","description":"The newest run's log (which=run) or the last test's (which=test) from byte offset on: its last lines and next_offset, to pass back for only what came since. maestro tail without a terminal.","inputSchema":{"type":"object","properties":{"offset":{"type":"integer","minimum":0},"lines":{"type":"integer","minimum":1,"maximum":400},"which":{"type":"string","enum":["run","test"]}}},"annotations":{"readOnlyHint":true}},)"
    R"({"name":"stop","description":"Stops the newest run (maestro stop); its worker undoes the boost.","inputSchema":{"type":"object","properties":{}},"annotations":{"destructiveHint":true}},)"
    R"({"name":"unfreeze","description":"Undoes a dead run's boost (maestro unfreeze).","inputSchema":{"type":"object","properties":{}}},)"
    R"({"name":"test","description":"The project's tests in the background (maestro test): GitHub's Tests run by default, here with local=true (only: ctest's -R regex). Follow with log which=test.","inputSchema":{"type":"object","properties":{"local":{"type":"boolean"},"only":{"type":"string"}}}},)"
    R"({"name":"project","description":"The project maestro builds; with folder, the one it builds from now on (maestro change proj -C <folder>).","inputSchema":{"type":"object","properties":{"folder":{"type":"string"}}}},)"
    R"({"name":"usage","description":"maestro's commands, the build's options and examples, from the program itself.","inputSchema":{"type":"object","properties":{}},"annotations":{"readOnlyHint":true}})"
    "]";

// A JSON-RPC message; the jsonrpc member and anything else are ignored.
struct Request {
  std::optional<rfl::Generic> id;
  std::string method;
  std::optional<rfl::Generic> params;
};

struct CallParams {
  std::string name;
  std::optional<rfl::Generic> arguments;
};

struct InitParams {
  rfl::Rename<"protocolVersion", std::optional<std::string>> protocol;
};

struct BuildArgs {
  std::vector<std::string> args;
};

struct LogArgs {
  std::optional<std::int64_t> offset;
  std::optional<int> lines;
  std::optional<std::string> which;
};

struct TestArgs {
  std::optional<bool> local;
  std::optional<std::string> only;
};

struct ProjectArgs {
  std::optional<std::string> folder;
};

struct Text {
  std::string type = "text";
  std::string text;
};

struct ToolResult {
  std::vector<Text> content;
  rfl::Rename<"isError", bool> error;
};

struct ServerInfo {
  std::string name = "maestro";
  std::string version;
};

struct Capabilities {
  rfl::Generic::Object tools;
};

struct InitResult {
  rfl::Rename<"protocolVersion", std::string> protocol;
  Capabilities capabilities;
  rfl::Rename<"serverInfo", ServerInfo> server;
  std::string instructions;
};

std::string reply(const rfl::Generic& id, std::string_view result) {
  return std::format(R"({{"jsonrpc":"2.0","id":{},"result":{}}})",
                     rfl::json::write(id), result);
}

std::string error_reply(const rfl::Generic& id, int code,
                        std::string_view message) {
  return std::format(
      R"({{"jsonrpc":"2.0","id":{},"error":{{"code":{},"message":{}}}}})",
      rfl::json::write(id), code, rfl::json::write(std::string(message)));
}

// A tool's arguments, typed: absent ones are an empty object.
template <class T>
std::expected<T, std::string> arguments_as(std::string_view json) {
  auto read = rfl::json::read<T>(json.empty() ? "{}" : std::string(json));
  if (!read) return std::unexpected(read.error().what());
  return std::move(*read);
}

std::string read_text(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

// Terminal colours out: the logs keep them for maestro tail.
std::string without_ansi(std::string_view text) {
  std::string out;
  out.reserve(text.size());
  for (std::size_t i = 0; i < text.size(); ++i) {
    if (text[i] == '\x1b' && i + 1 < text.size() && text[i + 1] == '[') {
      i += 2;
      while (i < text.size() &&
             !std::isalpha(static_cast<unsigned char>(text[i]))) {
        ++i;
      }
      continue;
    }
    out.push_back(text[i]);
  }
  return out;
}

ToolAnswer refused(std::string text) { return {std::move(text), true}; }

}  // namespace

LogPart read_log_part(const fs::path& log, std::size_t offset, int lines) {
  const std::string text = read_text(log);
  const std::size_t start = offset > 0 && offset <= text.size() ? offset : 0;
  const std::string clean = without_ansi(std::string_view(text).substr(start));
  std::vector<std::string> all;
  std::size_t from = 0;
  while (from < clean.size()) {
    const std::size_t end = clean.find('\n', from);
    if (end == std::string::npos) {
      all.push_back(clean.substr(from));
      break;
    }
    all.push_back(clean.substr(from, end - from));
    from = end + 1;
  }
  const auto keep = static_cast<std::size_t>(std::clamp(lines, 1, 400));
  LogPart part;
  part.next_offset = text.size();
  if (all.size() > keep) {
    part.skipped = all.size() - keep;
    all.erase(all.begin(),
              all.begin() + static_cast<std::ptrdiff_t>(part.skipped));
  }
  part.lines = std::move(all);
  return part;
}

bool run_alive(const fs::path& log) {
  fs::path pid_file = log;
  pid_file.replace_extension(".pid");
  const std::string text = read_text(pid_file);
  pid_t pid = 0;
  const char* first = text.data();
  const char* last = text.data() + text.size();
  if (std::from_chars(first, last, pid).ec != std::errc() || pid <= 0) {
    return false;
  }
  return Runs::is_worker(
      read_text(fs::path("/proc") / std::to_string(pid) / "cmdline"));
}

McpServer::McpServer(Runner& runner, fs::path self, EnterProject enter_project)
    : runner_(runner),
      self_(std::move(self)),
      enter_project_(std::move(enter_project)) {}

int McpServer::serve(std::istream& in,
                     const std::function<void(std::string_view)>& send) {
  std::string line;
  while (std::getline(in, line)) {
    if (line.find_first_not_of(" \t\r") == std::string::npos) continue;
    if (std::optional<std::string> answer = handle(line)) {
      answer->push_back('\n');
      send(*answer);
    }
  }
  return 0;
}

std::optional<std::string> McpServer::handle(std::string_view line) {
  auto request = rfl::json::read<Request>(std::string(line));
  const rfl::Generic null_id = std::nullopt;
  if (!request) {
    return error_reply(
        null_id, kParseError,
        std::format("not a JSON-RPC message: {}", request.error().what()));
  }
  // A notification (initialized, cancelled...): no reply.
  if (!request->id) return std::nullopt;
  const rfl::Generic& id = *request->id;
  const std::string params =
      request->params ? rfl::json::write(*request->params) : "{}";
  if (request->method == "initialize") {
    auto init = rfl::json::read<InitParams>(params);
    InitResult result{.protocol = init && init->protocol.get()
                                      ? *init->protocol.get()
                                      : std::string(kProtocol),
                      .capabilities = {},
                      .server = ServerInfo{.version = std::string(kVersion)},
                      .instructions = std::string(kInstructions)};
    return reply(id, rfl::json::write(result));
  }
  if (request->method == "ping") return reply(id, "{}");
  if (request->method == "tools/list") {
    return reply(id, std::format(R"({{"tools":{}}})", kTools));
  }
  if (request->method == "tools/call") {
    auto call_params = rfl::json::read<CallParams>(params);
    if (!call_params) {
      return error_reply(id, kInvalidParams, call_params.error().what());
    }
    const std::string arguments =
        call_params->arguments ? rfl::json::write(*call_params->arguments)
                               : "{}";
    ToolAnswer answer = call(call_params->name, arguments);
    const ToolResult result{.content = {Text{.text = std::move(answer.text)}},
                            .error = answer.error};
    return reply(id, rfl::json::write(result));
  }
  if (request->method.empty()) {
    return error_reply(id, kInvalidRequest, "no method");
  }
  return error_reply(id, kMethodNotFound,
                     std::format("no method {}", request->method));
}

ToolAnswer McpServer::call(std::string_view name, std::string_view arguments) {
  if (name == "status") return status();
  if (name == "build") {
    auto args = arguments_as<BuildArgs>(arguments);
    if (!args) return refused(std::format("build: {}", args.error()));
    return build(std::move(args->args));
  }
  if (name == "again") return again();
  if (name == "log") return log(arguments);
  if (name == "stop") return self_run({"stop"});
  if (name == "unfreeze") return self_run({"unfreeze"});
  if (name == "test") return test(arguments);
  if (name == "project") return project(arguments);
  if (name == "usage") return {usage_text() + "\n" + help_text()};
  return refused(std::format("no tool {}", name));
}

ToolAnswer McpServer::self_run(std::vector<std::string> words) {
  words.insert(words.begin(), self_.string());
  auto done = runner_.capture(words);
  if (!done) return refused(done.error());
  return {without_ansi(done->out), !done->ok()};
}

ToolAnswer McpServer::build(std::vector<std::string> args) {
  // One build, in the background: nothing after it (another command would
  // run in the foreground and hold the call), and maestro's own parser says
  // what's wrong with the rest.
  std::vector<std::string> words = {"B"};
  words.insert(words.end(), args.begin(), args.end());
  auto commands = parse_line(words);
  if (!commands) return refused(commands.error());
  if (commands->size() != 1 ||
      !std::holds_alternative<Build>(commands->front())) {
    return refused(
        "build: only the build's options (another command would hold the "
        "call; use its own tool)");
  }
  words.push_back("-B");
  return self_run(std::move(words));
}

ToolAnswer McpServer::again() {
  auto project = enter_project_();
  if (!project) return refused(project.error());
  auto settings = load_settings(kSettingsFile);
  if (!settings) return refused(settings.error());
  if (settings->args.empty()) {
    return refused(
        std::format("no build yet in {} to repeat", project->string()));
  }
  return build(settings->args);
}

ToolAnswer McpServer::log(std::string_view arguments) {
  auto args = arguments_as<LogArgs>(arguments);
  if (!args) return refused(std::format("log: {}", args.error()));
  auto project = enter_project_();
  if (!project) return refused(project.error());
  const bool tests = args->which.value_or("run") == "test";
  std::optional<fs::path> file =
      tests ? std::optional(fs::path(Runs::kLogs) / kTestLog)
            : Runs().newest_log();
  if (!file || !fs::exists(*file)) {
    return refused(tests ? "no test started from here yet"
                         : "no run log in logs/ yet");
  }
  const LogPart part =
      read_log_part(*file,
                    static_cast<std::size_t>(
                        std::max<std::int64_t>(0, args->offset.value_or(0))),
                    args->lines.value_or(kDefaultLines));
  std::string text = std::format(
      "log: {}\nrunning: {}\nnext_offset: {}\n", (*project / *file).string(),
      tests ? "?" : (run_alive(*file) ? "yes" : "no"), part.next_offset);
  if (part.skipped > 0) {
    text += std::format("({} earlier lines skipped)\n", part.skipped);
  }
  for (const std::string& line : part.lines) text += line + '\n';
  return {std::move(text)};
}

ToolAnswer McpServer::test(std::string_view arguments) {
  auto args = arguments_as<TestArgs>(arguments);
  if (!args) return refused(std::format("test: {}", args.error()));
  if (args->only && !args->local.value_or(false)) {
    return refused("test: only goes with local (ctest's -R runs here)");
  }
  auto project = enter_project_();
  if (!project) return refused(project.error());
  std::error_code error;
  fs::create_directories(Runs::kLogs, error);
  const std::string log = (fs::path(Runs::kLogs) / kTestLog).string();
  // Detached, its output in the log: a cloud run takes minutes, longer than
  // a call should hold. The last line says how it ended.
  std::vector<std::string> argv = {
      "sh", "-c",
      std::format(R"("$0" test "$@" > {0} 2>&1; echo "== exit $?" >> {0})",
                  log),
      self_.string()};
  if (args->local.value_or(false)) {
    argv.emplace_back("-l");
    if (args->only) argv.insert(argv.end(), {"-R", *args->only});
  }
  auto started = runner_.start(argv);
  if (!started) return refused(started.error());
  return {std::format("the tests started ({}); log which=test follows them",
                      args->local.value_or(false) ? "here" : "in the cloud")};
}

ToolAnswer McpServer::project(std::string_view arguments) {
  auto args = arguments_as<ProjectArgs>(arguments);
  if (!args) return refused(std::format("project: {}", args.error()));
  std::vector<std::string> words = {"change", "proj"};
  if (args->folder) words.insert(words.end(), {"-C", *args->folder});
  return self_run(std::move(words));
}

ToolAnswer McpServer::status() {
  auto project = enter_project_();
  if (!project) return refused(project.error());
  std::string text = std::format("project: {}\n", project->string());
  if (auto settings = load_settings(kSettingsFile);
      settings && !settings->args.empty()) {
    std::string words;
    for (const std::string& word : settings->args) words += " " + word;
    text += std::format("last build:{}\n", words);
  }
  if (std::optional<fs::path> log = Runs().newest_log()) {
    text += std::format("newest run: {} ({})\n", (*project / *log).string(),
                        run_alive(*log) ? "running" : "ended");
  } else {
    text += "no run yet\n";
  }
  return {std::move(text)};
}

}  // namespace maestro
