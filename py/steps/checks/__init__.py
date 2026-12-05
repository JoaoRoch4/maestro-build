"""What the command line asks of the checks (--check, --check-only, --ast,
--ir, --asm). The checks themselves are maestro's C++ since 2026-12-05:
`maestro step lint <preset>` (qmllint, clangd --check, clang-tidy,
clang-check --analyze, the outputs, Doxygen; src/lintstep.cpp,
src/cppchecks.cpp, src/astdump.cpp) and `maestro step pyright`.
"""

from .options import CHECK_JOBS, OUTPUTS, CheckOptions

__all__ = ["CHECK_JOBS", "OUTPUTS", "CheckOptions"]
