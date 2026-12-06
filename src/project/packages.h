// SPDX-License-Identifier: BSD-3-Clause

// The app's two packages, read from the project maestro builds (the user's
// request of 2026-12-03, "faz o maestro ler os pacotes do addresses.h"),
// never written here: py/steps/packages.py, the steps' own reader, in C++.

#ifndef MAESTRO_PACKAGES_H
#define MAESTRO_PACKAGES_H

#include <PCH.h>

namespace maestro {

/**
 * The installed app's id (the release APK's; the debuggable ones add their
 * suffix) and its Kotlin classes' package, Gradle's namespace, which
 * `am start -n` and the JNI names follow.
 */
struct Packages {
  std::string app;
  std::string classes;

  bool operator==(const Packages&) const = default;
};

/**
 * The text of the header's one-line `#define <name> "text"`, the only form
 * cmake/addresses.cmake reads (a definition broken after its name is one
 * line again); empty without one.
 */
std::string address_macro(std::string_view header, std::string_view name);

/**
 * The project's packages, at root:
 * - the id: OWL_APP_ID of src/core/addresses.h; in a project without it
 *   (OwlView before 2026-12-03), the applicationId of its Gradle file; when
 *   that sets none (the legacy branch), the classes' package, which Gradle
 *   then takes as the id too;
 * - the classes': OWL_JAVA_PACKAGE of the header; without it, the
 *   QT_ANDROID_PACKAGE_NAME of CMakeLists.txt.
 * The error, for what can't be read, names the files.
 */
[[nodiscard]] std::expected<Packages, std::string> read_packages(
    const std::filesystem::path& root);

}  // namespace maestro

#endif  // MAESTRO_PACKAGES_H
