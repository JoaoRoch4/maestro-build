AutorDone

As tarefas do `AutorTodo.md` que foram concluídas, e os pedidos do autor numa sessão que já saíram prontos. A IA escreve cada uma contando a solução, do jeito que o autor pediu no `AutorTodo.md`: explicando o que foi feito, para ensinar. O mais novo em cima. O que os agentes fizeram por conta própria fica no `done.md`.

## 6 dez 2026

### Os testes na build própria deles, o `maestro self test`, a fila `-xXD` e o `maestro test project current`

Pedidos: "primeiro tira os testes da build padrao", "todos os testes tem que ter build propria", "adiciona um maestro self test que compila com os testes", "pra testar o owlview maestro test project current", "xXD funcionar com o maestro fazendo uma fila de builds em vez de recusar" e "em build em fila nao abre". Commits `a5b8700`, `18e307f`, `cc08eeb` e `f03283f`.

**Os testes numa pasta só deles.** Antes, o `cmake --build build-termux` compilava o maestro **e** os dois executáveis de teste (`maestro_tests`, do Catch2, e `maestro_gtests`, do GoogleTest), sempre. Agora o `CMakeLists.txt` tem uma opção, `MAESTRO_TESTS`, desligada por padrão: sem ela o CMake nem procura o Catch2 e o GoogleTest. Dois presets novos a ligam, cada um com a sua pasta:
- `termux-tests` (pasta `build-termux-tests`), no celular;
- `fedora-tests` (pasta `build-fedora-tests`), no Linux (o proot e a nuvem).

O `termux` e o `fedora`, que fazem o executável que vai para o `~/.local/bin`, ficaram sem teste nenhum. O preço da pasta própria: ela compila o código do maestro de novo (cada pasta tem os seus `.o`). Por isso o `maestro self` comum não a compila.

**`maestro self` e `maestro self test`.** O `self` compila só o programa e instala. O `self test` faz primeiro a pasta dos testes: compila, roda o ctest e, só se tudo passar, compila o programa e instala. As seis etapas são uma tabela (`kSelfStages`, em `src/app/selfbuild.cpp`): cada linha diz a pasta (testes ou programa), o comando e se só roda quando a pasta ainda não tem `CMakeCache.txt` (o configure). O `self` comum pula as três linhas dos testes. O ctest roda com `--no-tests=error`: uma pasta sem testes falha, em vez de passar "verde" sem ter testado nada (a `build-termux` velha ainda tinha executáveis de teste antigos, que eu apaguei).

**A regra 7.** Você escolheu a prova nativa ("nativa"): uma mudança de código entra na `main` com o `native maestro self test` passando no celular. A nuvem roda sozinha depois do push e prova o build Linux; ela também passou a testar no `fedora-tests` e a fazer o `.elf` com o `fedora`.

**`maestro test project current`.** É o `maestro test` escrito por extenso: os testes do projeto lembrado (o OwlView), na nuvem por padrão ou com `-l` no celular. Outro nome no lugar de `current` é recusado (para trocar de projeto, `maestro change proj -C <pasta>`). Assim fica claro o que é de quem: `maestro self test` testa o maestro, `maestro test project current` testa o OwlView. As palavras do `test` viraram a tabela `kTestWords` (regra 11): cada linha é a palavra, o valor que ela pede (nenhum, "a regex" ou "current") e a função que ela aplica.

**A fila `-xXD`.** Antes, `-x` com `-D` ou `-X` era recusado ("--debuggable is a Debug build: not with --max-optimization"). Agora duas ou mais dessas letras fazem uma fila, um build por letra, na ordem do `--all` (`-x`, `-D`, `-X`): `-xXD` compila o `android-max`, o `android-debug` e o `android-relwithdebinfo`, um depois do outro, dentro do mesmo boost, e depois assina e instala os três. Nenhum abre, como no `--all`; por isso a fila recusa o `--log` (não haveria app aberto para seguir) e o `--check-only` (ele só checaria o primeiro). Com `-t` é a fila do Termux:X11 (`-txD`), com `-g` os APKs da nuvem (`-gXD`). O worker já sabia fazer uma lista de builds (é o `--all`); faltava a `targets_for()` montar a lista a partir das letras, o que ela faz com a mesma tabela `kPicks` de antes.

**Um tropeço na nuvem.** A primeira execução falhou: o ccache da nuvem entregou à pasta dos testes o PCH (o cabeçalho pré-compilado) feito na outra pasta, que aponta para os arquivos de lá. A nuvem tirava a pasta de build do hash do ccache (`CCACHE_NOHASHDIR`); agora não tira mais, e cada pasta tem o seu cache (`cc08eeb`). No celular isso não acontece, porque lá o caminho inteiro de cada pasta entra no hash. Depois um teste novo meu não compilava (um `StepRun` sem o `maestro::`, `f03283f`), e o `maestro self test` fez o que devia: parou nos testes e não instalou nada.

**Prova.** No `f03283f`: no celular, o `native maestro self test` com 204 de 204 testes e o maestro novo instalado; na nuvem, 204 de 204 (execução 47678783964).

### Sai o termux-docker; a nuvem no Ubuntu com cache e o .elf (item "!!!!")

Pedidos: "Consertar a merda que agente fez com termux docker. Rodar a nuvem no ubuntu com cache e fazer um .elf", e nesta sessão "deleta tudo relacioado a termux docker" e "refaz na nova". Commits `905885d` e `f17fc3b` (maestro-build) e `ca37797` (OwlView).

**O que era o termux-docker.** Uma imagem Docker que imita o Termux num servidor do GitHub, para a nuvem compilar o maestro com as mesmas ferramentas do celular. O problema é que o "Android" de dentro dela é o 9, e o celular é o 16: a libgit2 viu nos headers do Android 16 uma função (`qsort_r`) que a biblioteca C do Android 9 não tem, e o link falhava. Daí o "esquece termux docker" de ontem.

**O que saiu.** A pasta `.github/termux/` (o script que rodava dentro do Docker, a cópia do `extract.sh` e a lista de pacotes do Termux), o `maestro.yml` velho e os 15 caches `termux-*` da nuvem (uns 4,1 GB: o LLVM do celular, o vcpkg e o ccache). No OwlView saiu o `build-termux.yml`, o Termux:X11 compilado no termux-docker, que nunca tinha passado. Por isso o `maestro -tg` agora recusa ("the cloud build of Termux:X11 went with termux-docker"); o `-t` continua compilando no celular.

**O que ficou, e por quê.** Os triplets (`triplets/*.cmake`) ainda têm um comentário sobre o termux-docker. O vcpkg calcula o "hash ABI" de cada biblioteca a partir do conteúdo do triplet: mudar um byte dele, mesmo num comentário, faz o vcpkg achar que todas as bibliotecas mudaram e recompilar tudo, mais de 3 horas no celular. O ajuste da libgit2 sem o `qsort_r` também ficou: no celular ele não muda nada.

**A nuvem nova.** O `maestro.yml` roda num servidor Ubuntu com processador ARM (o mesmo tipo do celular), então o executável que sai roda no Fedora do proot. Ele compila o maestro como programa Linux (o preset `fedora`: a biblioteca C do Linux, a glibc, e a biblioteca C++ do GCC, a libstdc++), com o clang 23, o mesmo LLVM do celular. Três caches guardam o trabalho entre execuções: os pacotes do Ubuntu, as bibliotecas do vcpkg e o ccache (o cache do compilador). A primeira execução compilou as bibliotecas em uns 6 minutos; a segunda, com o cache, terminou tudo em 2 minutos.

**O .elf.** Cada execução que compila e passa nos testes sobe o executável como o artifact `maestro-linux-aarch64` (52 MB aberto). Baixe e marque como executável:

```sh
gh run download <número da execução> -R JoaoRoch4/maestro-build -n maestro-linux-aarch64 && chmod +x maestro
```

O `maestro help` dele responde no proot. O `.elf` de antes (`maestro-termux-aarch64`, o do Termux) saía do termux-docker e parou com ele.

**O que a nuvem não prova.** Ela usa a libstdc++, e o celular usa a libc++ do Termux. Dois erros que só a libc++ dá já chegaram à `main` assim. Eu propus exigir as duas provas antes da `main`, e você escolheu a nativa ("nativa"): uma mudança de código entra na `main` com o `maestro self test` passando no celular, e a nuvem roda sozinha depois do push, provando o build Linux. As duas pegam coisas diferentes: a primeira execução da nuvem nova falhou num código meu (`| std::ranges::to<std::vector>()`) que a libc++ do celular aceitava e a libstdc++ 14 do Ubuntu não; virou um laço comum (`f17fc3b`).

**Sem escadas de `if`.** Ao mexer no `-tg`, eu tinha posto mais um `if` numa função que já era uma escada deles, e você corrigiu: "vc ta enchendo o codigo de if violando a reegra do std variant". Agora:
- as 17 recusas das letras do build são a tabela `kOptionRules` (`src/app/options.cpp`): cada linha é um par (uma função que diz quando a regra se aplica, o motivo da recusa), e o `check()` só procura a primeira que se aplica;
- a escolha do preset é a tabela `kPicks` (`src/project/target.cpp`): cada linha diz "família, variante, alvo" (por exemplo "termux, debuggable, termux-debug"), e vale a primeira linha cujas opções estão ligadas;
- o `--all` é a tabela `kAllBuilds`.

Para mudar uma regra, mexe-se numa linha da tabela, sem procurar o `if` certo no meio da escada.

**Prova.** No celular, 200 de 200 testes (`native maestro self`, no `f17fc3b`); a nuvem verde no mesmo commit (execução 47671721946).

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

Esse `.elf` era o do Termux e saiu da nuvem junto com o termux-docker, no mesmo dia: o de hoje é o `maestro-linux-aarch64`, na entrada acima.

### Organizar o diretório do maestro em árvore como o OwlView e criar um file index

Commit `03cb538`.

Os 88 arquivos de `src/` foram para pastas por papel, como no OwlView: `core/`, `app/`, `run/`, `project/`, `steps/`, `checks/`, `phone/` e `ui/`. Na raiz ficaram o `main.cpp`, o `PCH.h` e o `tls_align.cpp`. Os `#include` continuam sem pasta (`#include "x.h"`): o `cmake/sourcedirs.cmake` põe cada pasta no caminho de busca do compilador e recusa o configure se dois headers tiverem o mesmo nome. O `docs/file-index.md` lista todo arquivo do repositório, pasta por pasta, com uma frase sobre o que cada pasta guarda.

### Organizar um unity build

Commit `e45c5a5`.

Num *unity build*, o CMake junta vários `.cpp` num arquivo só (um bloco) e compila o bloco de uma vez. Os headers em comum são lidos uma vez por bloco, e não uma por arquivo, e no celular isso economiza muito tempo. O `cmake/unity.cmake` faz como o do OwlView, mas sem o Python: junta os `.cpp` de cada pasta em blocos de até 32 KB e 8 arquivos. O `<build>/unity-blocks.txt` lista os blocos, e `-DMAESTRO_UNITY=OFF` desliga. O preço é que os nomes locais de um arquivo (`static`, namespace anônimo) não podem se repetir dentro de uma pasta, porque viram uma unidade de tradução só: dois nomes que iam colidir foram trocados.
