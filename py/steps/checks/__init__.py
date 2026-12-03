"""The checks, on request (--check, or --check-only), and the readable
outputs they can write: one class per file.

Every build ran the checks from the morning of 2026-10-25 (the user's rule
then) until that afternoon, when the user made them an option ("coloca essas
verificações por opção e não padrão": an -max build's 221 checks took longer
than the build). lint.py and cmake/checks.py until 2026-10-25, then
buildapk/checks.py, a package of classes since that evening (the user: "divide
o código em classes por arquivo"); they run in the worker's process, already
native.

From <build>/compile_commands.json (a native build's, with its PCH), over the
project's own files (src/; vendored and generated code stay out): clangd
--check on every source and header (clangd infers a header's flags from a
source; .clang-tidy's findings included), clang-tidy and clang-check
--analyze on every source. Into <build>/lint/, when asked: --ast
(clang-check -ast-dump as text, cut by AstDump to the top-level declarations
of the file and its own header, without Q_OBJECT's members, node addresses
and the project's absolute paths: the raw dump was megabytes of Qt's and
moc's code a file), --ir
(-S -emit-llvm) and --asm (-S -fno-lto: with ThinLTO on, -S alone gives IR).
Each result is kept in <build>/lint/state.json under a key of the command and
the dates of the file, the project headers it includes (followed through
theirs), .clang-tidy, .clangd and the database: what didn't change isn't run
again, and the result is the same, only sooner.

- job.py: Job (one check or output of one file), CompileCommand;
- sources.py: Sources (the compile database's own files, their jobs, keys
  and findings);
- tools.py: ToolRunner (the tools while they run; TOOLS stops them all);
- cpp.py: CppChecks (the C++ checks of a build, kept in state.json);
- qmllint.py: QmlLint; pyright.py: PyrightCheck (the front's);
- options.py: CheckOptions (what the command line asks);
- lint.py: Lint (the step: all of them on the build just made).
"""

from .cpp import CHECK_JOBS, CppChecks, check_jobs
from .job import OUTPUTS, CompileCommand, Job
from .lint import Lint
from .options import CheckOptions
from .pyright import PyrightCheck
from .qmllint import QmlLint
from .sources import Sources
from .tools import TOOLS, ToolRunner

__all__ = [
    "CHECK_JOBS", "OUTPUTS", "TOOLS", "CheckOptions", "CompileCommand",
    "CppChecks", "Job", "Lint", "PyrightCheck", "QmlLint", "Sources",
    "ToolRunner", "check_jobs",
]
