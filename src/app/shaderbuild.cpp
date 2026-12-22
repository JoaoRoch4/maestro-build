// SPDX-License-Identifier: BSD-3-Clause

#include "shaderbuild.h"

#include <PCH.h>

#include "options.h"

namespace maestro {

namespace fs = std::filesystem;

namespace {

using ShaderArgv = std::vector<std::string>;

struct LanguageRow {
  ShaderLanguage language;
  std::string_view extension;
  std::string_view name;
};
constexpr auto kLanguages = std::to_array<LanguageRow>({
    {ShaderLanguage::kGlsl, ".glsl", "GLSL"},
    {ShaderLanguage::kHlsl, ".hlsl", "HLSL"},
    {ShaderLanguage::kSlang, ".slang", "Slang"},
});

// A stage as a file's name, glslang and glslc write it, and dxc's profile.
struct StageRow {
  std::string_view extension;
  std::string_view profile;
  std::string_view name() const { return extension.substr(1); }
};
constexpr auto kStages = std::to_array<StageRow>({
    {".vert", "vs_6_0"},
    {".frag", "ps_6_0"},
    {".comp", "cs_6_0"},
    {".geom", "gs_6_0"},
    {".tesc", "hs_6_0"},
    {".tese", "ds_6_0"},
    // Mesh shaders came with shader model 6.5.
    {".task", "as_6_5"},
    {".mesh", "ms_6_5"},
});

// One shader for a compiler: every path is absolute.
struct ShaderJob {
  std::string program;
  std::string source;
  std::string output;
  std::string depfile; /**< Where the compiler lists the files it read. */
  const StageRow* stage = nullptr; /**< None for Slang: the code says it. */
};

constexpr std::string_view kVulkan = "vulkan1.3";

std::vector<ShaderArgv> glslang_glsl(const ShaderJob& job) {
  return {{job.program, "-V", "--target-env", std::string(kVulkan), "-S",
           std::string(job.stage->name()), "--depfile", job.depfile, "-o",
           job.output, job.source}};
}

std::vector<ShaderArgv> glslang_hlsl(const ShaderJob& job) {
  std::vector<ShaderArgv> commands = glslang_glsl(job);
  // -D: read the source as HLSL.
  commands.front().insert(commands.front().begin() + 2, {"-D", "-e", "main"});
  return commands;
}

std::vector<ShaderArgv> glslc_glsl(const ShaderJob& job) {
  return {{job.program, std::format("--target-env={}", kVulkan),
           std::format("-fshader-stage={}", job.stage->name()), "-MD", "-MF",
           job.depfile, "-o", job.output, job.source}};
}

std::vector<ShaderArgv> glslc_hlsl(const ShaderJob& job) {
  std::vector<ShaderArgv> commands = glslc_glsl(job);
  commands.front().insert(commands.front().begin() + 1,
                          {"-x", "hlsl", "-fentry-point=main"});
  return commands;
}

std::vector<ShaderArgv> dxc_hlsl(const ShaderJob& job) {
  const ShaderArgv common = {job.program,
                             "-spirv",
                             std::format("-fspv-target-env={}", kVulkan),
                             "-T",
                             std::string(job.stage->profile),
                             "-E",
                             "main"};
  ShaderArgv compile = common;
  compile.insert(compile.end(), {"-Fo", job.output, job.source});
  // Given -MF, dxc writes the list and no .spv: it takes a run of its own.
  ShaderArgv list = common;
  list.insert(list.end(), {"-MF", job.depfile, job.source});
  return {std::move(compile), std::move(list)};
}

std::vector<ShaderArgv> slangc_slang(const ShaderJob& job) {
  // No -entry: the .spv takes every [shader(...)] function, by its own name.
  return {{job.program, job.source, "-target", "spirv", "-profile", "spirv_1_6",
           "-fvk-use-entrypoint-name", "-depfile", job.depfile, "-o",
           job.output}};
}

// The compilers, each language's in the order they are tried.
struct CompilerRow {
  ShaderLanguage language;
  std::string_view variable; /**< vkc's, naming another program; or none. */
  std::array<std::string_view, 2> programs;
  std::string_view version; /**< The option that prints it. */
  std::vector<ShaderArgv> (*commands)(const ShaderJob&);
};
constexpr auto kCompilers = std::to_array<CompilerRow>({
    {ShaderLanguage::kGlsl,
     "VKC_GLSLANG",
     {"glslangValidator", "glslang"},
     "--version",
     &glslang_glsl},
    {ShaderLanguage::kGlsl, "", {"glslc"}, "--version", &glslc_glsl},
    {ShaderLanguage::kHlsl, "VKC_DXC", {"dxc"}, "--version", &dxc_hlsl},
    {ShaderLanguage::kHlsl,
     "VKC_GLSLANG",
     {"glslangValidator", "glslang"},
     "--version",
     &glslang_hlsl},
    {ShaderLanguage::kHlsl, "", {"glslc"}, "--version", &glslc_hlsl},
    {ShaderLanguage::kSlang, "VKC_SLANGC", {"slangc"}, "-v", &slangc_slang},
});

// Where to get one, said when a language has none.
struct InstallRow {
  ShaderLanguage language;
  std::string_view hint;
};
constexpr auto kInstalls = std::to_array<InstallRow>({
    {ShaderLanguage::kGlsl,
     "no glslang and no glslc (Termux: pkg install glslang or shaderc; "
     "Fedora: dnf install glslang)"},
    {ShaderLanguage::kHlsl,
     "no dxc, glslang or glslc (Termux: pkg install glslang or shaderc; "
     "Fedora: dnf install glslang)"},
    {ShaderLanguage::kSlang,
     "no slangc (the Vulkan SDK's, or github.com/shader-slang/slang/releases; "
     "$VKC_SLANGC names one outside the PATH)"},
});

// A folder that holds no source of the project's own.
bool foreign_folder(const fs::path& folder) {
  static constexpr auto kForeign = std::to_array<std::string_view>(
      {"build", "deps", "external", "libs", "logs", "node_modules", "spv",
       "third_party", "vcpkg_installed"});
  const std::string name = folder.filename().string();
  return name.starts_with('.') || name.starts_with("build-") ||
         std::ranges::contains(kForeign, name);
}

const StageRow* stage_named(const fs::path& extension) {
  const auto found =
      std::ranges::find(kStages, extension.string(), &StageRow::extension);
  return found == kStages.end() ? nullptr : &*found;
}

std::string contents_of(const fs::path& file) {
  std::ifstream in(file, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), {}};
}

fs::path beside(const fs::path& output, std::string_view suffix) {
  fs::path file = output;
  file += suffix;
  return file;
}

std::string without_shader_comments(std::string_view text) {
  std::string code;
  for (std::size_t at = 0; at < text.size();) {
    const std::string_view rest = text.substr(at);
    const bool line = rest.starts_with("//");
    if (!line && !rest.starts_with("/*")) {
      code += text[at++];
      continue;
    }
    const std::size_t end = line ? rest.find('\n') : rest.find("*/", 2);
    if (end == std::string_view::npos) break;
    at += line ? end : end + 2;  // the newline stays: it ends the line
  }
  return code;
}

// A Slang file made to be imported: "module math;" and no shader. slangc has
// nothing to make of it. One without that line is always compiled, so a typo
// in a shader's attribute is an error, not a file passed over.
bool only_imported(const fs::path& source) {
  static const std::regex module_line(
      R"((?:^|\n)\s*(?:module|implementing)\s+[\w."-]+\s*;)");
  static const std::regex shader(R"(\bshader\s*\(|\bnumthreads\b)");
  const std::string code = without_shader_comments(contents_of(source));
  return std::regex_search(code, module_line) &&
         !std::regex_search(code, shader);
}

// The files a depfile lists ("a.spv: a.glsl inc.glsl"), or nullopt when one
// is gone. It is make's syntax, but only glslang and slangc write a space in
// a name as "\ ": glslc and dxc leave it bare, so a piece that is no file
// takes the next ones in until it is.
std::optional<std::vector<fs::path>> files_listed(std::string_view text) {
  const std::size_t colon = text.find(": ");
  if (colon == std::string_view::npos) return std::nullopt;
  std::vector<fs::path> files;
  std::string name;
  auto piece_ends = [&] {
    std::error_code error;
    if (name.empty() || !fs::is_regular_file(name, error)) return false;
    files.emplace_back(std::exchange(name, {}));
    return true;
  };
  const std::string_view list = text.substr(colon + 2);
  for (std::size_t at = 0; at < list.size(); ++at) {
    const char c = list[at];
    const char next = at + 1 < list.size() ? list[at + 1] : '\0';
    if (c == '\\' && next == '\n') continue;  // the list goes on below
    if ((c == '\\' && (next == ' ' || next == '#')) ||
        (c == '$' && next == '$')) {
      name += list[++at];
      continue;
    }
    if (c != ' ' && c != '\n' && c != '\r') {
      name += c;
      continue;
    }
    if (!piece_ends() && !name.empty() && !name.ends_with(' ')) name += ' ';
  }
  while (name.ends_with(' ')) name.pop_back();
  if (!piece_ends() && !name.empty()) return std::nullopt;
  return files;
}

// Whether the .spv was made by this same stamp, after every file it is of.
bool current(const fs::path& output, std::string_view stamp) {
  std::error_code error;
  const fs::file_time_type made = fs::last_write_time(output, error);
  if (error || contents_of(beside(output, ".cmd")) != stamp) return false;
  const auto files = files_listed(contents_of(beside(output, ".d")));
  if (!files || files->empty()) return false;
  return std::ranges::all_of(*files, [made](const fs::path& file) {
    std::error_code gone;
    const fs::file_time_type changed = fs::last_write_time(file, gone);
    return !gone && changed <= made;
  });
}

// A path as the user would type it: from here, when it is under here.
std::string shown(const fs::path& path) {
  std::error_code error;
  const fs::path near = path.lexically_relative(fs::current_path(error));
  return near.empty() || *near.begin() == ".." ? path.string() : near.string();
}

// What a compiler that went well still has to say: its warnings (glslang also
// prints the file's name).
std::string warnings_of(std::string_view text) {
  std::string kept;
  for (const auto part : std::views::split(text, '\n')) {
    const std::string_view line(part.begin(), part.end());
    if (line.contains("arning") || line.contains("WARNING")) {
      kept += std::format("{}\n", line);
    }
  }
  return kept;
}

}  // namespace

ShaderBuild::ShaderBuild(Runner& runner, PhoneAccess access, std::ostream& out)
    : runner_(runner), access_(access), out_(out) {}

std::vector<fs::path> ShaderBuild::sources(const fs::path& folder) {
  std::vector<fs::path> found;
  std::error_code error;
  fs::recursive_directory_iterator entry(
      folder, fs::directory_options::skip_permission_denied, error);
  for (; !error && entry != fs::recursive_directory_iterator();
       entry.increment(error)) {
    std::error_code gone;
    if (entry->is_directory(gone)) {
      if (foreign_folder(entry->path())) entry.disable_recursion_pending();
      continue;
    }
    if (entry->is_symlink(gone) || !entry->is_regular_file(gone)) continue;
    if (std::ranges::contains(kLanguages, entry->path().extension().string(),
                              &LanguageRow::extension)) {
      found.push_back(entry->path());
    }
  }
  std::ranges::sort(found);
  return found;
}

int ShaderBuild::run(const std::vector<fs::path>& paths, bool again) {
  std::map<ShaderOutcome, int> count;
  for (const fs::path& path : paths) {
    std::error_code error;
    if (fs::is_directory(path, error)) {
      for (const fs::path& source : sources(path)) {
        ++count[one(source, false, again)];
      }
    } else if (fs::is_regular_file(path, error)) {
      ++count[one(path, true, again)];
    } else {
      ++count[failed(path, "no such file or folder")];
    }
  }
  if (count.empty()) {
    out_ << "shaders: no .glsl, .hlsl or .slang there\n" << std::flush;
    return 0;
  }
  out_ << std::format(
              "shaders: {} compiled, {} current, {} only included, {} failed\n",
              count[ShaderOutcome::kCompiled], count[ShaderOutcome::kCurrent],
              count[ShaderOutcome::kPassed], count[ShaderOutcome::kFailed])
       << std::flush;
  return count[ShaderOutcome::kFailed] == 0 ? 0 : 1;
}

ShaderOutcome ShaderBuild::one(const fs::path& source, bool named, bool again) {
  const fs::path extension = source.extension();
  const auto known = std::ranges::find(kLanguages, extension.string(),
                                       &LanguageRow::extension);
  // glslang's own names (blur.comp) only when asked for: in a Qt project they
  // are qsb's sources, which become no .spv.
  const StageRow* stage = stage_named(
      known == kLanguages.end() ? extension : source.stem().extension());
  if (known == kLanguages.end() && stage == nullptr) {
    return failed(source, "no shader (.glsl, .hlsl or .slang)");
  }
  const ShaderLanguage language =
      known == kLanguages.end() ? ShaderLanguage::kGlsl : known->language;
  if (language == ShaderLanguage::kSlang) {
    stage = nullptr;
    if (only_imported(source)) return ShaderOutcome::kPassed;
  } else if (stage == nullptr) {
    if (!named) return ShaderOutcome::kPassed;
    return failed(source,
                  "its name has no stage: blur.comp.glsl (vert, frag, comp, "
                  "geom, tesc, tese, task or mesh)");
  }

  const std::optional<Found>& compiler = compiler_of(language);
  if (!compiler) {
    return failed(
        source,
        std::ranges::find(kInstalls, language, &InstallRow::language)->hint);
  }
  const fs::path output = source.parent_path() / "spv" /
                          std::format("{}.spv", source.filename().string());
  const fs::path depfile = beside(output, ".d");
  const std::vector<ShaderArgv> commands =
      kCompilers[compiler->row].commands({.program = compiler->program,
                                          .source = source.string(),
                                          .output = output.string(),
                                          .depfile = depfile.string(),
                                          .stage = stage});
  std::string stamp;
  for (const ShaderArgv& argv : commands) stamp += shell_join(argv) + '\n';
  stamp += compiler->version;
  if (!again && current(output, stamp)) return ShaderOutcome::kCurrent;

  std::error_code error;
  fs::create_directories(output.parent_path(), error);
  if (error) {
    return failed(
        source, std::format("can't make {}: {}", output.parent_path().string(),
                            error.message()));
  }
  auto forget = [&] {
    std::error_code gone;
    for (const fs::path& file : {output, depfile, beside(output, ".cmd")}) {
      fs::remove(file, gone);
    }
  };
  forget();
  std::vector<ShaderArgv> all = commands;
  if (has_validator()) {
    all.push_back(
        {"spirv-val", "--target-env", std::string(kVulkan), output.string()});
  }
  std::string warnings;
  for (const ShaderArgv& argv : all) {
    const std::expected<Captured, std::string> ran = capture(argv);
    if (!ran || !ran->ok()) {
      forget();
      return failed(source, std::format("{}\n{}", shell_join(argv),
                                        ran ? ran->out : ran.error()));
    }
    warnings += warnings_of(ran->out);
  }
  std::ofstream(beside(output, ".cmd"), std::ios::binary) << stamp;
  out_ << std::format("{} -> {}\n{}", shown(source), shown(output), warnings)
       << std::flush;
  return ShaderOutcome::kCompiled;
}

ShaderOutcome ShaderBuild::failed(const fs::path& source,
                                  std::string_view why) {
  while (why.ends_with('\n')) why.remove_suffix(1);
  out_ << std::format("{}: failed: {}\n", shown(source), why) << std::flush;
  return ShaderOutcome::kFailed;
}

const std::optional<ShaderBuild::Found>& ShaderBuild::compiler_of(
    ShaderLanguage language) {
  const auto [slot, first] = compilers_.try_emplace(language);
  if (!first) return slot->second;
  for (std::size_t row = 0; row < kCompilers.size(); ++row) {
    const CompilerRow& compiler = kCompilers[row];
    if (compiler.language != language) continue;
    std::vector<std::string> programs(compiler.programs.begin(),
                                      compiler.programs.end());
    const char* other = compiler.variable.empty()
                            ? nullptr
                            : std::getenv(compiler.variable.data());
    if (other != nullptr && *other != '\0') programs = {other};
    for (const std::string& program : programs) {
      if (program.empty()) continue;
      const auto answer = capture({program, std::string(compiler.version)});
      if (answer && answer->ok()) {
        slot->second = {.row = row, .program = program, .version = answer->out};
        return slot->second;
      }
    }
    if (other != nullptr && *other != '\0') {
      out_ << std::format("${} ({}) doesn't run\n", compiler.variable, other);
    }
  }
  return slot->second;
}

bool ShaderBuild::has_validator() {
  if (!validator_) {
    const auto answer = capture({"spirv-val", "--version"});
    validator_ = answer && answer->ok();
  }
  return *validator_;
}

std::expected<Captured, std::string> ShaderBuild::capture(
    std::vector<std::string> argv) {
  if (access_.natively()) argv = termux(access_, std::move(argv));
  return runner_.capture(argv);
}

}  // namespace maestro
