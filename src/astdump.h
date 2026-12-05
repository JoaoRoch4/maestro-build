// SPDX-License-Identifier: BSD-3-Clause

// clang's AST dump made readable: the file's own declarations only
// (checks/astdump.py, in C++).

#ifndef MAESTRO_ASTDUMP_H
#define MAESTRO_ASTDUMP_H

#include <PCH.h>

#include "maestrobase.h"

namespace maestro {

/**
 * Keeps, out of `clang-check --ast-dump`, the top-level declarations of the
 * source and its own header (x.cpp and x.h), whole, without node addresses
 * and with the project's paths relative to its root (2026-10-25, the user:
 * "parece que tá gerando AST em apenas arquivos Qt e não em formato
 * legível"). clang prints a location's file only when it differs from the
 * last one printed, so the file a node is in comes from reading the dump in
 * order.
 */
class AstDump : public MaestroBase {
 public:
  AstDump(const std::filesystem::path& source,
          const std::filesystem::path& root);

  /** The project's files from its root, others by their last two parts. */
  std::string short_name(const std::string& path);
  /** A line without node addresses, its paths short. */
  std::string tidy(const std::string& line);
  /**
   * The file a node's line is in: the first location's, unless that is only
   * a line or column of the last file printed (current); empty when it has
   * none (clang's built-in declarations).
   */
  static std::string where(const std::string& line, const std::string& current);
  /** Writes the readable dump; returns how many declarations it kept. */
  int filter(std::istream& dump, std::ostream& out);

 private:
  std::string real(const std::string& path);

  std::string source_;
  std::string root_;
  std::set<std::string> own_;
  std::map<std::string, std::string> real_;
};

}  // namespace maestro

#endif  // MAESTRO_ASTDUMP_H
