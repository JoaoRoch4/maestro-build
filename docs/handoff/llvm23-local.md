# Handoff: o LLVM 23 da nuvem no Termux nativo

Para o Claude Code local, no celular. Apague este arquivo no commit que registrar o resultado.

O LLVM 23.1.7 para o Termux já foi compilado na nuvem (`JoaoRoch4/termux-llvm`, execução 47572426402, 2026-12-06, artifact `llvm-aarch64-47572426402`, até 2027-01-05). O build local da receita (passos 1 a 4 do `docs/llvm23-plano.md`) não é mais preciso. Esta branch já troca o preset `termux` e o `LLVM_RUN` do `maestro.yml` para o 23.

Prompt para colar:

> Leia o `CLAUDE.md` do maestro-build e este handoff. No Termux nativo (pelo `native`, numa janela tmux, log num arquivo): 1) `gh run download 47572426402 -R JoaoRoch4/termux-llvm -D ~/llvm-debs`; 2) `bash extract.sh ~/llvm-debs/llvm-aarch64-47572426402`, o `extract.sh` do `JoaoRoch4/termux-llvm` (`gh api repos/JoaoRoch4/termux-llvm/contents/extract.sh --jq .content | base64 -d > extract.sh`; a cópia daqui saiu com o termux-docker em 2026-12-06) (cria o `~/llvm-23`, sem mexer no `~/llvm-22`, que o OwlView continua usando); 3) confira `~/llvm-23/bin/clang++ --version`, um hello world com `#include <format>` compilado e rodado, e que o `_LIBCPP_VERSION` é 210000; 4) no maestro-build, na branch `claude/project-thread-m7cjah`: `native sh -c "cmake --preset termux && cmake --build build-termux -j 3 && ctest --test-dir build-termux -j 3 && cmake --install build-termux"` (o preset já aponta para o `~/llvm-23`; o caminho do compilador mudou, então o ninja recompila tudo e o vcpkg recompila as bibliotecas). Se um passo falhar, pare e me mostre o erro; não troque o triplet nem o OwlView. No fim, me diga o tempo de cada passo, o tamanho do `~/llvm-23` e o resultado dos testes, registre no `docs/llvm23-plano.md` e apague este handoff no mesmo commit.
