# Para o Claude Code local: o build do maestro no Termux nativo

**Apague este arquivo depois de ler** (o usuário pediu: é só uma passagem de contexto
entre a sessão na nuvem e a local). Apague no mesmo commit da correção.

## Contexto

- O porte do `buildApk` para C++ terminou em 2026-12-05 (PRs 5 a 8): não há mais
  `py/`, o build inteiro é C++ (`src/front.cpp`, `src/worker.cpp`, `src/runlog.cpp`
  e os passos `maestro step …`).
- O CI (`.github/workflows/maestro.yml`) passou em todos, mas ele compila no Linux
  com a **libstdc++**. O celular compila no **Termux nativo** (não no proot) com o
  clang 22 do `~/llvm-22` e a **libc++**, e lá apareceu um erro que o CI não pega.
- A sessão na nuvem não consegue compilar com a libc++ do Termux (sem vcpkg, sem o
  `~/llvm-22`), por isso a correção é sua.

## O erro (o usuário, no Termux nativo)

```
termux ~/fedora/projects/maestro-build (main) % cmake --build build-termux -j 3
[51/143] Building CXX object C...ro_core.dir/src/cppchecks.cpp.
FAILED: [code=1] CMakeFiles/maestro_core.dir/src/cppchecks.cpp.o
.../src/cppchecks.cpp:254:29: error: call to 'to_string' is ambiguous
  254 |                           : std::to_string(when.time_since_epoch().count())));
      |                             ^~~~~~~~~~~~~~
.../usr/include/c++/v1/string:3878:34: note: candidate function
 3878 | _LIBCPP_EXPORTED_FROM_ABI string to_string(int __val);
 ... (todas as sobrecargas de to_string)
1 error generated.
ninja: build stopped: subcommand failed.
```

Na libc++, o `rep` do `std::filesystem::file_time_type` é `__int128`, e o
`std::to_string` não tem sobrecarga para ele. Na libstdc++ é `int64_t`.

Atenção: o `cmake --install build-termux` rodou depois do build que falhou e
copiou o `maestro` **antigo** (de antes do PR 8, que ainda procura o `py/`) para
o `~/.local/bin`. Use `&&` entre os comandos.

## O prompt

```
Leia docs/handoff/2026-12-05-libcxx-termux.md.

No src/cppchecks.cpp (por volta da linha 254), troque
  std::to_string(when.time_since_epoch().count())
por
  std::to_string(std::chrono::duration_cast<std::chrono::nanoseconds>(when.time_since_epoch()).count())
(o rep de nanoseconds é de 64 bits nas duas bibliotecas).

Depois procure em src/ e tests/ outros usos de .time_since_epoch().count() ou de
file_time_type que vão para to_string, std::format ou um inteiro, e corrija do
mesmo jeito. Corrija também qualquer outro erro que só a libc++ dê.

Compile no Termux nativo:
  cmake --build build-termux -j 3 && ctest --test-dir build-termux -j 3 && cmake --install build-termux

Quando tudo passar, apague docs/handoff/2026-12-05-libcxx-termux.md e faça um
commit em português (explique a diferença libc++/libstdc++) e o push.
```
