// SPDX-License-Identifier: BSD-3-Clause

#include "astdump.h"

#include <PCH.h>

namespace maestro {

namespace fs = std::filesystem;

namespace {

// A location clang prints with its file: "/path/to/x.h:12:3",
// "<built-in>:1:1".
const std::regex& location() {
  static const std::regex pattern(
      R"((<built-in>|<scratch space>|/[^:<>,\s]+):\d+:\d+)");
  return pattern;
}

// A node's address ("0xb400007bf8332b90"), and the "prev"/"parent" ones.
const std::regex& address() {
  static const std::regex pattern(R"( (?:(?:prev|parent) )?0x[0-9a-f]+)");
  return pattern;
}

std::string real_path(const std::string& path) {
  std::error_code error;
  const fs::path resolved = fs::weakly_canonical(path, error);
  return error ? path : resolved.string();
}

}  // namespace

AstDump::AstDump(const fs::path& source, const fs::path& root)
    : source_(source.string()), root_(real_path(root.string()) + "/") {
  const std::string stem =
      (fs::path(real_path(source.string())).replace_extension()).string();
  for (const char* extension :
       {".cpp", ".cc", ".cxx", ".c", ".h", ".hpp", ".hh"}) {
    own_.insert(stem + extension);
  }
}

std::string AstDump::real(const std::string& path) {
  auto found = real_.find(path);
  if (found == real_.end()) {
    found = real_.emplace(path, path.starts_with('/') ? real_path(path) : path)
                .first;
  }
  return found->second;
}

std::string AstDump::short_name(const std::string& path) {
  const std::string resolved = real(path);
  if (resolved.starts_with(root_)) return resolved.substr(root_.size());
  if (!path.starts_with('/')) return path;
  const auto last = path.rfind('/');
  const auto before = last == 0 ? std::string::npos : path.rfind('/', last - 1);
  return before == std::string::npos ? path.substr(last + 1)
                                     : path.substr(before + 1);
}

std::string AstDump::tidy(const std::string& line) {
  const std::string bare = std::regex_replace(line, address(), "");
  std::string out;
  std::size_t from = 0;
  for (auto it = std::sregex_iterator(bare.begin(), bare.end(), location());
       it != std::sregex_iterator(); ++it) {
    const std::smatch& match = *it;
    out.append(bare, from, match.position(0) - from);
    out += short_name(match[1].str());
    out.append(bare, match.position(1) + match.length(1),
               match.length(0) - match.length(1));
    from = match.position(0) + match.length(0);
  }
  out.append(bare, from);
  return out;
}

std::string AstDump::where(const std::string& line,
                           const std::string& current) {
  if (line.substr(0, line.find('>')).contains("<invalid sloc>")) return {};
  std::smatch found;
  if (std::regex_search(line, found, location())) {
    static const std::regex relative(R"(<(?:line|col):)");
    const std::string before = line.substr(0, found.position(0));
    if (!std::regex_search(before, relative)) return found[1].str();
  }
  return current;
}

int AstDump::filter(std::istream& dump, std::ostream& out) {
  std::string current;
  bool keeping = false;
  bool dropping = false;  // A member from someone else's file (Q_OBJECT's).
  int kept = 0;
  out << std::format(
      "# The AST of {}: its own declarations (Qt's, the standard library's "
      "and moc's left out)\n",
      short_name(source_));
  for (std::string line; std::getline(dump, line);) {
    const bool top = line.starts_with("|-") || line.starts_with("`-");
    const bool member =
        line.size() >= 4 &&
        (line.starts_with("| ") || line.starts_with("  ")) &&
        (line.substr(2, 2) == "|-" || line.substr(2, 2) == "`-");
    const std::string where_now =
        top || member ? where(line, current) : std::string();
    if (top) {
      keeping = !where_now.empty() && own_.contains(real(where_now));
      dropping = false;
      if (keeping) {
        ++kept;
        out << '\n';
      }
    } else if (member && keeping) {
      // Q_OBJECT's members are written in Qt's qtmetamacros.h.
      dropping = !where_now.empty() && !own_.contains(real(where_now));
    }
    for (auto it = std::sregex_iterator(line.begin(), line.end(), location());
         it != std::sregex_iterator(); ++it) {
      current = (*it)[1].str();
    }
    if (keeping && !dropping) out << tidy(line) << '\n';
  }
  return kept;
}

}  // namespace maestro
