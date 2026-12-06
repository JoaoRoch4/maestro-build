# Handoff: conferir o `maestro mcp` no celular

A sessão na nuvem de 2026-12-05 escreveu o `src/app/mcp.cpp` e o
`tests/gtest_mcp.cpp` e os conferiu só com um PCH falso (clang 20 com
libstdc++, e `-fsyntax-only` com a libc++ 20): os 15 testes passaram. O
preset `termux` (clang 22 + libc++ 21) não roda na nuvem, e o `maestro.yml`
compila o maestro como programa Linux (desde 2026-12-06), então não prova o
celular. Falta o build de verdade.

Prompt para o Claude Code local, no proot, na raiz do maestro-build, no
branch `claude/project-thread-galnwc`:

```
Confira o maestro MCP deste branch no celular. Rode
native sh -c "cmake --build build-termux -j 3 && ctest --test-dir build-termux -j 3 && cmake --install build-termux"
(com `cmake --preset termux` antes se o build-termux não existir). Se falhar,
corrija só o que for do src/app/mcp.cpp, do tests/gtest_mcp.cpp ou da ligação
com a Session; se a correção pedir outra coisa, pare e me pergunte. Depois
confira o servidor de verdade:
printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{}}' '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"status","arguments":{}}}' | maestro mcp
(as duas respostas em JSON, uma por linha, nada mais no stdout). E o sem o
programa: uv run --script maestromcp/tests/smoke.py. Com tudo verde, apague
este handoff no commit e diga o resultado.
```
