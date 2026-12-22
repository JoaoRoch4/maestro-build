// SPDX-License-Identifier: BSD-3-Clause
// A project's shaders compiled to SPIR-V (the user, 2026-12-22: "Faz o
// maestro compilar glsl hlsl e slang"): `maestro shaders`, by the rules of
// vkl's vkc, so both read the same folder.
#ifndef MAESTRO_SHADERBUILD_H
#define MAESTRO_SHADERBUILD_H

#include <PCH.h>

#include "maestrobase.h"
#include "phone.h"
#include "process.h"

namespace maestro {

/** The languages maestro compiles, by the file's extension. */
enum class ShaderLanguage : std::uint8_t {
  kGlsl,  /**< blur.comp.glsl: the stage is in the name. */
  kHlsl,  /**< blur.comp.hlsl: so is it here. */
  kSlang, /**< blur.slang: the code says it, `[shader("compute")]`. */
};

/** What became of one shader. */
enum class ShaderOutcome : std::uint8_t {
  kCompiled,
  kCurrent, /**< Its .spv is as new as all it was made from. */
  kPassed,  /**< Made to be included or imported: no .spv of its own. */
  kFailed,
};

/**
 * Every .glsl, .hlsl and .slang to `spv/<its full name>.spv` beside it, for
 * Vulkan 1.3, each only when something changed: the source, a file it
 * includes or imports (the compiler's own list, `<name>.spv.d`), the
 * command or the compiler's version (`<name>.spv.cmd`). One that fails
 * loses its old .spv, so nobody loads it, and the others go on.
 *
 * The compilers are programs, the first of each language's that answers:
 * glslang or glslc for GLSL; dxc, glslang or glslc for HLSL; slangc for
 * Slang. vkc's variables ($VKC_GLSLANG, $VKC_DXC, $VKC_SLANGC) name another.
 * They run on the side maestro runs, with Termux's PATH in Termux: a .spv is
 * the same whoever makes it. With a spirv-val, each .spv is checked too.
 */
class ShaderBuild : public MaestroBase {
 public:
  ShaderBuild(Runner& runner, PhoneAccess access, std::ostream& out);

  /**
   * The shaders under folder, sorted: no build folder, dependency, hidden
   * folder or link is entered.
   */
  [[nodiscard]] static std::vector<std::filesystem::path> sources(
      const std::filesystem::path& folder);

  /**
   * Compiles what paths name, folders and files (absolute); again: even
   * what is current. 0, or 1 when a shader failed or a path isn't there.
   */
  [[nodiscard]] int run(const std::vector<std::filesystem::path>& paths,
                        bool again);

 private:
  /** A compiler that answered: its row in the table, its name, its version. */
  struct Found {
    std::size_t row = 0;
    std::string program;
    std::string version;
  };

  // named: the file itself was on the line, not only its folder.
  ShaderOutcome one(const std::filesystem::path& source, bool named,
                    bool again);
  ShaderOutcome failed(const std::filesystem::path& source,
                       std::string_view why);
  // The language's first compiler that answers, asked once a run.
  const std::optional<Found>& compiler_of(ShaderLanguage language);
  bool has_validator();
  // On the side maestro runs, with its PATH.
  std::expected<Captured, std::string> capture(std::vector<std::string> argv);

  Runner& runner_;
  PhoneAccess access_;
  std::ostream& out_;
  std::map<ShaderLanguage, std::optional<Found>> compilers_;
  std::optional<bool> validator_;
};

}  // namespace maestro

#endif  // MAESTRO_SHADERBUILD_H
