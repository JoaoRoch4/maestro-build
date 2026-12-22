---
name: typescript
description: "Use when touching maestro's TypeScript (src/ts: exit.mts, exit.test.mts, dist/exit.mjs, tsconfig.json, tsconfig.build.json, package.json) or the build of a TypeScript project (ProjectKind::kNpm, src/app/npmbuild.h, the ImageBoardHelper's npm run build/check/deploy, logs/npm-*.log); when the typescript workflow fails (types, \"dist differs\", node:test); when bumping TypeScript or @types/node; when tsc or node_modules fails on one side (Termux vs the container) but not the other."
---

# maestro and TypeScript

Two things here are TypeScript, and they run in different places:

1. **maestro's own `src/ts`** (the user, 2026-12-05: "adiciona o typescript no
   projeto"): `exit.mts`, maestro's exit codes as an agent or an MCP server reads them
   (`Reporter::kRefused` is 2, Ctrl+C is 130, any other code is the failed step's). Its
   `dist/` is **committed** and the phone runs it on Termux's Node, with no `tsc` there
   ("usa o npm mesmo").
2. **The projects maestro builds that are TypeScript** (2026-12-22, "Faz o maestro
   compilar o ts do ibh", "build, check e deploy"): a folder with `.git` and a
   `package.json` whose scripts have `build` is a `kNpm` project (the ImageBoardHelper).
   Its `maestro B` runs `npm run -s build`, then `check`, then `deploy`, each only after
   the one before passed (`src/app/npmbuild.h`), logged in the project's
   `logs/npm-<date>.log`. Only `-B` and `-L` apply; the APK letters are refused.

## src/ts

| What | Where |
|---|---|
| The module and its test | `src/ts/exit.mts`, `src/ts/exit.test.mts` (`node --test`) |
| The checks (everything, tests included, nothing emitted) | `src/ts/tsconfig.json`: ES2022, Node's types, strict, `noUncheckedIndexedAccess`, `exactOptionalPropertyTypes`, `erasableSyntaxOnly`, `verbatimModuleSyntax`; the flags are OwlView's `src/ts` ones |
| The output | `src/ts/tsconfig.build.json` → `src/ts/dist/` (ES2023 with Node's types, for Termux's Node); imports name `./x.mts`, `rewriteRelativeImportExtensions` makes them `./x.mjs` |
| The cloud | `.github/workflows/typescript.yml` (its own paths: a change only in `src/ts` never starts `maestro.yml`) |

```sh
cd src/ts && npm ci && npm run check && npm run build && npm test
git diff --exit-code -- dist     # what the cloud checks: dist/ is tsc's output
```

- `erasableSyntaxOnly`: no `enum`, `namespace` or parameter properties; the tests run
  the `.mts` files on Node's type stripping, so only syntax Node can erase.
- A code that C++ defines (`Reporter` in `src/app/reporter.h`, `src/main.cpp`) and
  `exit.mts` names changes in both, in one commit. (`exit.mts`'s header still says
  `src/reporter.h`, from before the folders.)
- Code, comments and this documentation in English; commits in Portuguese (`CLAUDE.md`).

## TypeScript 7 and the two sides

Every project here is on TypeScript 7 (the user, 2026-12-22: "atualiza todos pro 7").
It is the native (Go) compiler: `node_modules` holds **its binary for one platform**
(`@typescript/typescript-linux-arm64` in the container), so `npm ci` runs on the side
that will run `tsc`, and the maestro runs a project's npm on the side it runs on, never
through `native`. A `node_modules` made in the container fails in native Termux, and the
reverse. TypeScript 7 has no `tsserver.js`: the LSP is its own `tsc --lsp --stdio` (the
`typescript-native-lsp@local` plugin, `~/.local/bin/ts-native-lsp`).

## Common mistakes

| Symptom | Cause |
|---|---|
| `typescript` workflow: `dist` differs | `.mts` changed without `npm run build`, or built with another TypeScript |
| `tsc` can't find its binary | `node_modules` made on the other side; `npm ci` again on this one |
| `maestro B -x` on the ImageBoardHelper refused | APK letters on a `kNpm` project: only `-B` and `-L` |
