// maestro's exit codes as an agent reads them (src/reporter.h, src/main.cpp):
// what a debug bridge or an MCP server will say of a run. The first module of
// src/ts (the user, 2026-12-05: "adiciona o typescript no projeto"), built as
// OwlView's: tsc's output in dist/ is committed, so maestro's build needs no
// Node, and quickjs-ng (vcpkg.json) is the engine to run it in maestro.

/** argparse's code for arguments maestro refuses (Reporter::kRefused). */
export const REFUSED = 2
/** Ctrl+C, as a shell reports it: 128 plus SIGINT (Reporter::kInterrupted). */
export const INTERRUPTED = 130

/** What an exit code means; any other code is the failed step's own. */
export type ExitKind = 'ok' | 'refused' | 'interrupted' | 'failed'

/** What maestro's exit code says, for an agent's answer. */
export function exitKind(code: number): ExitKind {
  if (code === 0) return 'ok'
  if (code === REFUSED) return 'refused'
  if (code === INTERRUPTED) return 'interrupted'
  return 'failed'
}
