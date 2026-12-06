# Plano: LLVM 23 no proot e no Termux nativo

2026-12-05. Pedido do usuário: "um plano para compilar o llvm 23 no proot e no termux" (a nuvem é outro trabalho, no `JoaoRoch4/termux-llvm`). Nada foi executado ainda; as decisões estão no fim.

**Atualização, 2026-12-06:** o lado do Termux nativo veio pronto da nuvem: o `termux-llvm` compilou o LLVM 23.1.7 (execução 47572426402, com o patch dos runtimes, que passa o sistema Android e o `CMAKE_SYSTEM_PROCESSOR` aos builtins e aos runtimes). Os passos 1 a 4 abaixo não são mais precisos: basta baixar o artifact e seguir do passo 5 (`docs/handoff/llvm23-local.md`). O preset `termux` e o `LLVM_RUN` já apontam para o 23, a pedido do usuário ("Faz e prompt").

## Resumo

No Termux nativo, o caminho é a mesma receita `libllvm` do termux-packages que o `termux-llvm` usa na nuvem, rodada no próprio celular. Ela sai em `.deb` iguais aos de hoje, e o `extract.sh` os põe em `~/llvm-23` sem mexer no `~/llvm-22`. No proot, o LLVM 23 é só para o Fedora (clangd, clang-format, um build de teste com a libstdc++). Ele não serve aos presets `termux`, que rodam no Bionic. Antes do build longo, um teste curto confere se o defeito dos builtins (`clang_rt.builtins-aarch64.a` sem o `-android`) acontece também no aparelho.

| Lado | O que sai | Onde fica | Para quê |
| --- | --- | --- | --- |
| Termux nativo | `.deb` do `libllvm` 23 (clang, lld; a libc++ continua a do Termux) | `~/llvm-23`, ao lado do `~/llvm-22` | os presets `termux` do maestro e do OwlView, o NDK |
| Proot Fedora | LLVM 23 para glibc | `/usr` (dnf) ou `~/opt/llvm-23` | clangd, clang-format, um build de teste no proot |

Nada troca o `~/llvm-22` nem o caminho do compilador nos presets. A troca é outro passo, num commit só, depois de tudo conferido (regras do `CLAUDE.md`).

## Termux nativo

A receita roda no Termux nativo, numa janela da sessão tmux, nunca no proot. Cada passo tem um ponto de parada: se ele falhar, o agente para e pergunta.

1. **Pegar a receita.** Clonar o `termux/termux-packages` no commit que o `termux-llvm` usa, mais os commits do LLVM 23 (o branch `llvm-23`, 3 commits, versão 23.1.7, como na execução 47543486015 da nuvem). Um clone raso, fora do `~/projects`.
    - Parada: a receita marca `TERMUX_PKG_ON_DEVICE_BUILD_NOT_SUPPORTED`? Se sim, não dá para rodar no aparelho como está: perguntar.
2. **Conferir o espaço e a memória.** Espaço livre pelo `fs.statfsSync` do Node (o `/bin/df` do Android quebra) e `free`. Se sobrar pouco espaço, parar e perguntar o que pode sair.
3. **Teste curto dos builtins** (minutos, não horas). Configurar a receita e compilar só o alvo `builtins`. Depois, conferir o nome do arquivo que sai em `lib/clang/23/lib/`.
    - Saiu `aarch64-unknown-linux-android24/libclang_rt.builtins.a` ou `linux/libclang_rt.builtins-aarch64-android.a`: o defeito da nuvem não acontece no aparelho, porque o CMake do Termux já se vê como Android. Seguir.
    - Saiu `clang_rt.builtins-aarch64.a` sem o `-android`: tentar uma vez a correção pontual, `-DBUILTINS_aarch64-unknown-linux-android24_CMAKE_SYSTEM_NAME=Android` e o mesmo com `RUNTIMES_`, no configure da receita. Se não resolver, parar e perguntar.
    - Medir quanto tempo levou este passo: ele dá a primeira estimativa do build inteiro.
4. **Build inteiro.** `./build-package.sh -I libllvm` numa janela tmux, com `-j 3` e `LLVM_PARALLEL_LINK_JOBS=1` (o link do clang é o pico de memória). Celular na tomada. O log vai para um arquivo, e o agente lê só o fim dele.
5. **Extrair.** O `extract.sh <pasta dos .deb>` do `JoaoRoch4/termux-llvm` gera o `~/llvm-23` (a cópia em `.github/termux/` saiu com o termux-docker em 2026-12-06). Ele deixa o `libLLVM` do sistema e o `~/llvm-22` como estão.
6. **Conferir o compilador.** `~/llvm-23/bin/clang++ --version`, um hello world com `#include <format>` linkado e rodado, e o `_LIBCPP_VERSION` (continua 210000, porque a libc++ é a do Termux).
7. **Build de prova do maestro, sem mudar o repositório.** `cmake --preset termux -B build-llvm23 -DCMAKE_CXX_COMPILER=$HOME/llvm-23/bin/clang++`, e depois `cmake --build build-llvm23 -j 3 && ctest --test-dir build-llvm23 -j 3`, sem o `install`. O vcpkg recompila as bibliotecas, porque o hash ABI muda.
8. **Relatório e pergunta.** Tempo de cada passo, tamanho do `~/llvm-23` e testes que passaram. A troca nos presets (e o `LLVM_RUN` da nuvem) é decisão do usuário.

## Proot Fedora

Primeiro o pacote pronto, e só depois a compilação. O Fedora 45 já traz o LLVM 23 (`llvm-libs-23.1.1`, [pacotes do Fedora](https://packages.fedoraproject.org/pkgs/llvm/llvm-libs/fedora-45.html); [mudança LLVM 23](https://fedoraproject.org/wiki/Changes/LLVM-23)). Compilar no proot custa caro: cada processo passa pelo ptrace, e a primeira compilação do WASM do Image Board Helper levou uns 25 min ali contra 12 no nativo.

1. **Ver a versão do Fedora.** `cat /etc/fedora-release` e `dnf list --available 'clang*' 'llvm*'`.
    - O dnf oferece o 23 como pacote à parte (sem trocar o clang do sistema)? Instalar esse. Senão, ir para o passo 2: o clang do sistema não muda ("deixa os dois").
2. **Compilar da fonte, só se o dnf não tiver.** Tag `llvmorg-23.1.7` (a mesma versão do Termux), clone raso. Projetos `clang;lld;clang-tools-extra`, runtimes `compiler-rt;libcxx;libcxxabi;libunwind`, alvo `AArch64` só, `Release`, `LLVM_PARALLEL_LINK_JOBS=1`, compilado pelo clang ou GCC do Fedora com `-j 3`. Instala em `~/opt/llvm-23`, sem tocar no `/usr`.
    - Parada: uma etapa leva mais que o dobro do medido no Termux? Parar e perguntar se vale continuar.
3. **Conferir.** `clang++ --version`, um hello world com a libstdc++ e outro com `-stdlib=libc++`, e o `clangd --check` num fonte do maestro.

## Riscos e o que não fazer

| Risco | Sinal | O que fazer |
| --- | --- | --- |
| Memória no link do clang | o processo morre sem erro, ou o Termux é fechado | `LLVM_PARALLEL_LINK_JOBS=1`, `-j 2`, e retomar com o mesmo comando (o ninja continua de onde parou) |
| Aquecimento | o build fica mais lento, ou a bateria passa de 90 °C | celular na tomada e sem outros apps, como no boost do `buildApk.py`; o limite é o calor, não a prioridade |
| Android mata o Termux num build longo | a janela tmux some | as proteções do `docs/qtmediaplayer.md` do Image Board Helper (wake lock, otimização de bateria desligada) |
| Espaço | `No space left on device` | conferir antes (passo 2); a pasta de build do LLVM passa de 10 GB |
| O defeito dos builtins volta | `Could NOT find Threads`, `Detecting C compiler ABI info - failed` | é o mesmo da nuvem: a correção do passo 3, uma tentativa, depois perguntar |

O que este plano não faz, e só faz com um pedido: trocar o `~/llvm-22` ou o caminho do compilador nos presets, mudar o triplet, apagar caches, usar termux-docker ou outro container, ou mexer no `termux-llvm`.

O tempo do build inteiro no aparelho é desconhecido. O passo 3 dá a primeira medida, e ela entra no relatório antes do passo 4.

## Decisões (o usuário, 2026-12-05)

- Versão: 23.1.7 ("S").
- Termux: o build longo pode rodar no celular ("Sim").
- Proot: "Deixa os dois". O clang atual do sistema fica, e o LLVM 23 entra ao lado, em `~/opt/llvm-23` (o dnf só se ele instalar o 23 sem trocar o do sistema).
- Quem executa: o Claude Code local, pelo `native` ("Native"), seguindo este plano passo a passo, com os pontos de parada.

O que se sabe da receita do LLVM 23 no Termux (o defeito dos builtins, a execução 47543486015) vem da sessão local de 2026-12-05, não de uma página.
