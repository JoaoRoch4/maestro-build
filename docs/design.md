# maestro: o buildApk em C++, com menu de setas e toque

*(Até 2026-12-01 o `buildInteractive/`, com o lançador `./build`; renomeado a pedido do usuário: "deixa o executável só maestro", "renomeia o dir pra maestro também".)*

*(Desde 2026-12-03 um repositório próprio, `JoaoRoch4/maestro-build`, a pedido do usuário: "renomeia o diretorio para só maestro-build, cria o git gh do projeto". Onde este texto diz `maestro/…` ou `buildInteractive/…`, leia a raiz deste repositório; os passos que ainda não são C++ estão em `py/` daqui, não no projeto que o maestro compila.)*

Data: 2026-11-17. Pedido do usuário, por voz.

## Intenção

Um subprojeto C++ em `maestro/`, na raiz do QtMediaPlayer, que:

- com argumentos, aceita os mesmos do `./buildApk.py` (as mesmas letras, que se combinam, e os mesmos nomes longos) e também **palavras soltas, como o CMake** (pedido do usuário: `./build -b max log`, hoje `maestro -b max log`): um nome longo sem os traços, inteiro ou por um começo único, com o valor depois dele ou depois de `=`;
- sozinho, sem argumentos, abre no terminal do Termux um menu com as opções do build, navegável pelas setas (a fileira extra de teclas do Termux) e por toque (o Termux manda os toques como cliques de mouse quando o programa liga o rastreamento de mouse);
- **roda o build ele mesmo, no Termux nativo**, sem o Python e sem o proot (pedido do usuário: "o próprio código em C++ rode diretamente no Termux os comandos de build e o resto sem precisar do proot");
- no proot só desenha o menu e repassa a execução ao binário nativo pelo `native` (que não tem stdin, por isso o menu fica do lado do proot);
- fala com o adbd do celular pelo protocolo do adb sobre TLS, com o **OpenSSL** do vcpkg, sem o binário `adb` (até 2026-12-01 o BoringSSL, pedido do usuário; trocado a pedido dele, "e usar o open pro adb", porque o BoringSSL não convive com o OpenSSL que a libssh pede);
- guarda as escolhas do menu com o **reflect-cpp** (pedido do usuário).

## Abordagens consideradas

1. **Só um menu que chama o `buildApk.py`.** Pouco código, nenhuma lógica duplicada. Recusada pelo usuário: ele quer o C++ fazendo o build.
2. **Um porte do `buildapk/` para C++, em etapas** (escolhida). O `buildapk/` tem umas 3.900 linhas, então o porte vai por etapas. Cada etapa fica completa no que cobre. **O maestro nunca chama o `./buildApk.py` nem o `buildapk/`** (o usuário, 2026-12-01: "é para não usar o buildApk.py em nenhum momento"). O que ainda não está em C++ roda do `maestro/py`, um projeto uv do próprio maestro (uma cópia adaptada do `buildapk/`) no Python 3.15 dele: no Termux o `~/python-3.15`, compilado com o clang 22, e fora dele o 3.15 do uv. Cada execução diz numa linha que passou pela ponte. A ponte fica o menor possível (o usuário, no mesmo dia: "no final tudo tem que estar em C++ o máximo possível"): nada novo é escrito em Python, e o que é pequeno vai direto para C++ (o `tail` e o `stop` já foram, na classe `Runs`).

## Etapas

O boost fica para a última etapa (escolha do usuário, 2026-11-17: "deixe o boost por último").

1. **Argumentos, menu e o pipeline principal:**
   - a tabela de opções, o parser (letras combinadas, valor no fim como `-xj2`, `-o` repetível), todas as regras de conflito do `CommandLine.check()` com as mesmas mensagens, e o `target()`;
   - o menu FTXUI;
   - os passos, na ordem e nas condições do Python:
     - a bateria (`-f`), `-c`, o vcpkg (só quando as entradas dele mudaram), o configure (só quando os presets mudaram);
     - o build, com um job por 700 MB livres (de 2 a 4, ou `-j`) e uma nova tentativa no "Pointer tag … was truncated";
     - a assinatura (chave de release, ou a de debug com `-D`/`-X`);
     - `install -r -g` pelo adb próprio (o rish como reserva), e abrir o app;
     - `-t`/`-p` com o `run-termux.sh`/`qml-preview.sh`;
   - também `-n`, `-r`, `-l`, `-L`, `-B`, `-T`, `-K`, `-P`, `-e`.
2. **As verificações e o resto:** `-C`/`-k`/`-N`/`-o`/`-a`/`-i`/`-s`/`-d` (com o cache `lint/state.json`), `-g`, `-v`. `-E`/`-W` não se aplicam (compilam o próprio buildApk Python).
3. **O estado do celular, por último:** boost/unboost, `-u`, `-w`, `-M`, com o `.buildApk-boost.json` exatamente no formato do Python (um boost morto de um tem de ser desfeito pelo `-u` do outro).

Até a etapa 3, nenhum build do maestro faz o boost, e cada execução diz isso numa linha. O `-b` é aceito.

## Restrições

- **Convivência com o `buildApk.py`:**
  - os mesmos logs (`logs/buildApk-<preset>-<data>.log`, os 20 mais novos) e o mesmo `<log>.pid`;
  - o binário nativo roda com `--native-rerun --run-log <log>` no argv (ele se re-executa assim logo no início), de modo que o `-K` de um para a execução do outro.
- **Regras do repositório:**
  - nunca desinstalar num `INSTALL_FAILED_UPDATE_INCOMPATIBLE`;
  - nunca o instalador do Android;
  - nunca a chave de debug no app;
  - nunca ligar a depuração sem fio.
- **C/C++:** estilo Google (o `.clang-format` da raiz), o clangd limpo em todo fonte (`maestro/.clangd` aponta para `build/`), build com `-j 3`.
- **Testes:** primeiro, com o Catch2 (como o `codeindex/`), para a lógica pura: o parser, as regras, o alvo, os presets, os pacotes do adb, o shell v2, o mDNS e as configurações. O GoogleTest com o gmock entra ao lado dele para os comandos que rodam o git, o gh e os passos contra um executor falso. Enquanto a ponte existir, o teste `cli_drift` do ctest compara a tabela de opções com o parser do `maestro/py` (`steps/cli.py`), para pegar a próxima opção nova.

## Como é feito (decisões do Claude)

- **Dois presets, como no `codeindex/`:**
  - `termux` em `build-termux/`: só nativo, o clang 22 do `~/llvm-22`, triplet `arm64-termux`; o binário que faz o build do app;
  - `ci` em `build-ci/`: a nuvem (`.github/workflows/maestro.yml`), o clang 22 do apt.llvm.org.
  - Os dois compilam o OpenSSL e a libssh (o usuário, 2026-12-01: "pode ligar").
- **vcpkg.json:** `ftxui`, `reflectcpp[yaml]`, `catch2`, `gtest`, `fmt`, `termcolor`, `utfcpp` e `indicators` (saída colorida e animação no terminal, pedidos do usuário de 2026-12-01), `openssl` (o TLS do adb próprio) e `libssh` (sem as features padrão dela, o servidor e o pcap). A baseline fica no `vcpkg-configuration.json` (a do `~/vcpkg` do Termux, a mesma do vcpkg do Fedora e do `.github/vcpkg-commit`). O OpenSSL compila uma vez no celular (o port usa o perl do Termux); depois vem do cache binário do vcpkg.
- **O código:** o `main.cpp` tem uma instância e uma chamada (`Maestro maestro(argc, argv); return maestro.run();`, o código de saída levando o 2 das recusas, o 130 do Ctrl+C e o dos passos); todo o resto são classes sob uma raiz vazia, `MaestroBase`, como o `AppBase` do app (o usuário, 2026-12-01). Toda thread é um `std::jthread`: as perguntas e o menu numa, a animação em outra, o trabalho na principal, e esperar uma resposta nunca congela o maestro. Desde 2026-12-05 o menu de tela cheia também roda na thread de entrada da `TerminalUi` (`Ui::menu()` devolve um `std::future`): a `Session` segue trabalhando enquanto ele espera uma tecla (para os daemons parados do Kotlin, e o que ela diz entra pela `Ui`, guardado até o menu sair), e a animação (o spinner) gira na outra thread enquanto o `maestro test` acompanha a execução da nuvem. Os passos do `py/`, o `tail` e o ctest recebem o terminal (`hand_over()`/`take_back()`), sem spinner por cima. Sem terminal (pelo `native` ou pelo buildmcp), o menu responde nada na hora e o maestro pede um comando. Todo módulo inclui só o `src/PCH.h` de fora (a biblioteca padrão, o POSIX e as bibliotecas do vcpkg, cada include um `IWYU pragma: export`), pré-compilado uma vez e reaproveitado pelos alvos.
- **As cores do terminal** são do termcolor (o usuário, 2026-12-01: "usa o termcolor para o script ser compatível com o Windows ou usa #ifdef"): escapes ANSI no POSIX, os atributos do console no Windows. A `LineColor` pinta num `std::ostream`, nunca numa string, porque no Windows a cor só existe no `std::cout` do console. Se a saída leva cor (um terminal, sem `NO_COLOR`) se decide com `#ifdef _WIN32` (`_isatty`) ou `isatty`. Os testes ligam as cores num `std::ostringstream` com `termcolor::colorize` e montam o esperado com os mesmos manipuladores.
- **Os testes do projeto: `maestro test` e o `-T`** (2026-12-05): `test` (ou `test -g`) acompanha a execução `Tests` (`tests.yml`) do commit da branch no GitHub: uma em andamento ou que passou, senão dispara uma nova; avisa quando o HEAD daqui não é o do GitHub. `test -l [-R REGEX]` configura, compila e roda o ctest do `tests/` do projeto com o preset `termux`, só no Termux; um `-R` sozinho já é `-l`. O `-T` de um build (a palavra `test-after`) roda o `test` padrão depois de um build que deu certo, e `maestro B -x test` dá no mesmo: `test` é um comando, então fecha o build e vem depois dele. A classe é a `TestRun`, com tudo pelo `Runner`.
- **Os testes do maestro:** dois executáveis, um por framework (cada um tem o seu `main`), com o mesmo PCH: `maestro_tests` (Catch2, a lógica pura) e `maestro_gtests` (GoogleTest com gmock, o que roda o git e o gh contra um `Runner` falso, como a `TestRun`). O ctest roda os dois (`ctest -L gtest` só os do GoogleTest).
- **O daemon do Kotlin só fica aberto enquanto um build o usa** (o usuário, 2026-12-01: "o daemon do kotlin só pode estar aberto quando estiver sendo usado. se não estiver desliga"). A `KotlinDaemons` lê o `/proc` e manda SIGTERM a cada `KotlinCompileDaemon` quando nenhum cliente do Gradle (`GradleWrapperMain`, `GradleMain`) está rodando; enquanto um estiver, outra sessão pode estar compilando, e todos ficam. A `Session` faz isso antes e depois dos passos. O `/proc` e o `kill` são parâmetros, para os testes usarem uma árvore falsa e nunca sinalizarem um processo real. A ponte `maestro/py` segue a mesma regra no fim do worker dela.
- **O adb próprio:**
  - `CNXN` → `STLS` → TLS 1.3 com um certificado autoassinado gerado da `~/.android/adbkey` do Termux (o adbd confere a chave pública, que já está pareada);
  - `AUTH` por assinatura para o modo TCP sem TLS;
  - `shell,v2,raw:` para os comandos, `exec:cmd package install -S` para instalar.
  - A porta vem, nesta ordem, do `-P`, da última que funcionou (nas configurações), do `native --adb` e da consulta mDNS (`_adb-tls-connect._tcp`).
- **Do celular para o computador:** pela libssh, no próprio processo do maestro (SSH e SFTP), no mesmo OpenSSL do adb; nunca o `ssh` do sistema (o usuário, 2026-12-01: "usa o do processo agora já que mudou", depois de trocar o BoringSSL pelo OpenSSL). O BoringSSL saiu por isso: o port dele recusa compilar com o OpenSSL instalado, e a libssh exige o OpenSSL.
- **As configurações**, em YAML pelo reflect-cpp:
  - `.maestro.yaml` na raiz do projeto (ignorado pelo git): os argumentos do último build dali, que o menu abre marcados e o `maestro again -C` repete;
  - `maestro/maestro.yaml` em `$XDG_CONFIG_HOME` (ou `~/.config`): o projeto lembrado (o maestro roda de qualquer pasta e faz o build dele; `maestro change proj -C <pasta>` troca) e o último build de qualquer projeto (`maestro again -L`).
- **O executável:** um nome só, `maestro` (`maestro/build-termux/maestro`; o usuário, 2026-12-01: "deixa o executável só maestro"), no PATH pelo `cmake --install maestro/build-termux`, que o copia para o `~/.local/bin` do Termux. Ele não disputa nome com a pasta `build/` do app, que fica onde está: o `build-standard/` de 2026-11-17 só existia para liberar o `./build` e nunca foi feito.
- **O PC:** fica para depois. Lá os passos também rodam pelo `maestro/py`, no Python 3.15 do uv, nunca pelo `./buildApk.py`.
- **As pastas de build em `build/`, o `ready-apk/` e a limpeza** (2026-12-05, portados do `layout.py`, `readyapk.py` e `cleanup.py` do OwlView, que mudou em 2026-12-03 e 2026-12-04): os alvos (`target.cpp`) estão em `build/build-<nome>`, o do dia a dia em `build/build-no-op`, como o `binaryDir` dos presets. Antes dos passos, a `BuildLayout` move uma vez as pastas do layout antigo (`build/` como a do `android`, `build-*/` ao lado) para `build/`, só sem o `CMakeCache.txt` e o `CMakeFiles/`, e reaponta o `.qmlls.ini` e um link `compile_commands.json` na raiz. Depois de um build que deu certo e foi acompanhado até o fim (não o `-B`, cujo worker ainda roda), a `ReadyApk` copia cada APK que ele assinou para `ready-apk/<pacote>-<versão>.apk` (a versão do `VERSION` da pasta de build, que o `-g` grava com a do commit, senão a do checkout), e a `BuildCleanup` esvazia o `buildtrees/` e o `packages/` do vcpkg de cada preset (o vcpkg vem do `CMAKE_TOOLCHAIN_FILE`, lido do `CMakePresets.json` com a herança pela classe `Presets`; nada enquanto um vcpkg roda) e apaga os logs dos daemons do Gradle que já pararam; nunca na nuvem nem no `-k`. O que elas dizem vai também para o log da execução. A assinatura continua no `py/`; a cópia é C++.
- **Os passos em C++ chamados pelo worker do `py/`** (2026-12-05, o usuário: "passa pra c++ também o vcpkg", depois "adb, boost, assinatura, cmake/gradle em c++"): enquanto o worker ainda for Python, cada passo portado vira `maestro step <nome> <args>`, e o worker o roda pelo `MAESTRO_BIN` (o `Steps` põe o caminho do próprio maestro e o `MAESTRO_PROJECT` no ambiente dos passos), na mesma ordem e com a saída no mesmo log. O primeiro é o vcpkg (`VcpkgStep`, `maestro step vcpkg <preset>`): o vcpkg, os triplets, as overlays, o ambiente e a pasta de build vêm do preset pela `Presets`; pula quando o carimbo `.buildApk-installed` é mais novo que os manifestos, os presets e tudo em `ports/` e `triplets/`; os jobs vêm da memória livre (`jobs.h`, o `build_jobs()` do Python). Depois vem o build do alvo inteiro (`CMakeStep`, `maestro step target <preset> [--clean] [--jobs N] [--verbose]`): limpa (fica a `unitybuild/`), o vcpkg, o configure (pulado num configure que terminou), o passo `java` do Gradle (`GradleStep`), o build (uma nova tentativa depois de um "Pointer tag"; a saída do passo do APK inteira em `logs/gradle-*.log` e o daemon em `logs/java-*.log` pela `ApkOutput`, os 20 mais novos de cada) e, com `--verbose`, a árvore do Maven; `maestro step gradle-stop <preset>` para o daemon do Gradle. O `Runner::stream` passa cada linha, stderr junto, enquanto o programa roda. A assinatura é a `SignStep` (`maestro step sign <preset>`, também os presets da nuvem, cujo APK é assinado aqui): a chave de release (`release.keystore` e a senha em `release.pass`) ou a de debug para os depuráveis, na `~/.android` do Termux no celular; sem a chave ela para, nunca cai na de debug. O telefone é o `src/phone.cpp` (`maestro step install <preset> [--port P] [--no-prompt] [--open] [--log]`): o adb do Termux (a porta dada, o `native --adb`, o mDNS num servidor adb próprio na 5038, e por último a porta perguntada no terminal, com as Opções do desenvolvedor abertas no celular), o rish quando o adb cai, os avisos do Termux:API, o `adb install -r -g` ou o `pm install` pelo rish, abrir o app e o log dele sem o ruído do sistema. Uma chave diferente da do app instalado para o passo, e nunca desinstala nada. O front chama `--connect-only` antes do worker (o prompt precisa do terminal) e `--log-only` depois dele. O boost também é C++ (`src/boost.cpp`, `maestro step boost [--browsers-on]`, `unboost` e `unfreeze`, que o `maestro unfreeze` chama direto): o shell do celular pelo adb ou pelo rish (`phone_shell`), o que congelar (os apps do usuário que rodam, os pesados do sistema, todo Firefox, menos os mantidos e o próprio app), o `.buildApk-boost.json` gravado antes de congelar (o JSON é o do Python) e desfeito no fim ou no próximo run. No `py/` fica só o `with Boost(...)` em volta dos passos do worker.
- **O índice do código depois do build** (o usuário, 2026-12-05: "nos dois", junto com o `docmcp` do OwlView, que também atualiza entre um build e outro quando é barato): depois de um build bom de APK aqui, a `CodeIndexStep` roda o `codeindex index` do próprio projeto (sem `--build`: ele lê o build de `compile_commands.json` mais novo, o que acabou de sair) (`codeindex/build-termux/codeindex` no celular, `codeindex/build/codeindex` no PC) e mostra uma linha com o que ele fez. Nunca faz o primeiro índice (sem `.cache/codeindex/index.db`, é à mão), nunca roda num build da nuvem, do Termux:X11 ou no `-k`, e nunca muda o código de saída do build.
