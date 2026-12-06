AutorDone

As tarefas do `AutorTodo.md` que foram concluídas, e os pedidos do autor numa sessão que já saíram prontos. A IA escreve cada uma contando a solução, do jeito que o autor pediu no `AutorTodo.md`: explicando o que foi feito, para ensinar. O mais novo em cima. O que os agentes fizeram por conta própria fica no `done.md`.

## 6 dez 2026

### Uma pasta de build recomeça sozinha quando o clang muda

Pedido: "por que -x e -A nao funcuonam", e depois "sim". Commit `cb2f8d0`.

**O problema.** O `maestro -x` e o `-A` falhavam com `PCH file … uses an older format that is no longer supported`. PCH (*precompiled header*) é um arquivo em que o clang guarda os headers já processados (Qt, std…), para não reprocessá-los a cada `.cpp`. O formato dele muda a cada versão do clang, e o clang 23 se recusa a ler um PCH gravado pelo 22.

**Por que o ninja não refez o PCH.** O ninja só recompila um arquivo quando a linha de comando ou um header muda. O `clang++` do NDK é um script (*wrapper*) que o `termux-patch-ndk.sh` aponta para o `~/llvm-*` mais novo: trocar o 22 pelo 23 mudou o que roda por dentro, mas não o caminho do compilador nem a linha de comando. Para o ninja, nada mudou (`ninja -n -d explain` respondeu "no work to do"). Os PCHs do `build-max`, do `build-debug` e do `build-relwithdebinfo` do OwlView eram de 5 dez, 18:45; o LLVM 23 chegou às 20:53.

**A solução.** Na primeira configuração de uma pasta, o CMake anota no `CMakeFiles/<versão do cmake>/CMakeCXXCompiler.cmake` qual compilador achou e a versão dele (`22.1.8`). Agora, antes de cada alvo, o maestro roda `<esse compilador> --version`. Se a versão do clang que ele responde for outra, o maestro esvazia a pasta como o `-c` faria (a `unitybuild/` fica) e escreve as duas versões na tela. Se o compilador não responder, ou não for o clang, nada é apagado. O código está no `CMakeStep::clean` e no `configured_compiler()` (`src/project/compiler.cpp`). O `-C` usa a mesma leitura para escolher as ferramentas do `~/llvm-<major>`.

**Prova.** O `native maestro self` passou nos 200 testes no celular, três deles novos (`tests/gtest_cmakestep.cpp`). A nuvem 47666257300 ficou verde. **Falta ver num build real:** a primeira vez que o `build-no-op`, o `build-debug` ou o `build-relwithdebinfo` compilarem, a tela mostra a linha "…starts over".

### A linha do pthread não conta como erro

Pedido: "ignora esse erro do pthreads que é rigistrado como erro". Commit `8614e21`.

`-- Performing Test CMAKE_HAVE_LIBC_PTHREAD - Failed` não é um erro. No configure, o CMake compila programinhas de teste para descobrir como o sistema funciona. Esse aí pergunta se dá para usar threads sem linkar uma biblioteca à parte, e o "Failed" é a resposta "não" desse teste. No Android, a pthread fica dentro da libc, e a linha seguinte (`Check if compiler accepts -pthread - yes`) resolve. A tela do maestro pintava a linha de vermelho e somava um erro, porque ela tem a palavra "Failed". Agora toda linha que começa com `-- Performing Test ` é texto comum (`LineColor::kind()`, `src/ui/linecolor.cpp`). Um erro de verdade com `failed` continua vermelho, e o teste confere os dois casos.

### O .elf na nuvem (parte do item "!!!!")

Pedido: "faz a nuvem gerar .elf". Commit `76960a3`.

O `maestro.yml` já compilava e testava o maestro na nuvem, mas jogava o executável fora no fim. Agora, quando o build e os testes passam, ele sobe o `build-termux/maestro` (um ELF do Termux) como o artifact `maestro-termux-aarch64`: 21,9 MB zipado, 75 MB aberto, porque vem com as informações de depuração. O zip não guarda a permissão de execução, então baixe e marque assim:

```sh
gh run download <número da execução> -R JoaoRoch4/maestro-build -n maestro-termux-aarch64 && chmod +x maestro
```

O resto do item continua no `AutorTodo.md`: a nuvem no Ubuntu com cache, e o maestro fazer builds, downloads e log detalhado na nuvem.

### Organizar o diretório do maestro em árvore como o OwlView e criar um file index

Commit `03cb538`.

Os 88 arquivos de `src/` foram para pastas por papel, como no OwlView: `core/`, `app/`, `run/`, `project/`, `steps/`, `checks/`, `phone/` e `ui/`. Na raiz ficaram o `main.cpp`, o `PCH.h` e o `tls_align.cpp`. Os `#include` continuam sem pasta (`#include "x.h"`): o `cmake/sourcedirs.cmake` põe cada pasta no caminho de busca do compilador e recusa o configure se dois headers tiverem o mesmo nome. O `docs/file-index.md` lista todo arquivo do repositório, pasta por pasta, com uma frase sobre o que cada pasta guarda.

### Organizar um unity build

Commit `e45c5a5`.

Num *unity build*, o CMake junta vários `.cpp` num arquivo só (um bloco) e compila o bloco de uma vez. Os headers em comum são lidos uma vez por bloco, e não uma por arquivo, e no celular isso economiza muito tempo. O `cmake/unity.cmake` faz como o do OwlView, mas sem o Python: junta os `.cpp` de cada pasta em blocos de até 32 KB e 8 arquivos. O `<build>/unity-blocks.txt` lista os blocos, e `-DMAESTRO_UNITY=OFF` desliga. O preço é que os nomes locais de um arquivo (`static`, namespace anônimo) não podem se repetir dentro de uma pasta, porque viram uma unidade de tradução só: dois nomes que iam colidir foram trocados.
