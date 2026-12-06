# CLAUDE.md

O `maestro` é o `buildApk.py` do OwlView reescrito em C++23: compila, assina e instala o APK do projeto lembrado (hoje o `~/projects/OwlView`). Sem argumentos, abre um menu FTXUI (setas e toque). Fala com o adbd por TLS (OpenSSL), sem o binário `adb`. Desde 2026-12-05 é todo C++: não há `py/`, e o maestro **nunca** chama o `./buildApk.py`.

Fale português com o usuário. Código, comentários e documentação do código em inglês; um comentário que cita um pedido do usuário leva a data e as palavras dele em português. Commits e `docs/design.md` em português.

**O `AutorTodo.md` vem antes de tudo** (escrito pelo usuário, 2026-12-06), antes de qualquer TODO de agente. Não o edite sem um pedido. Uma tarefa concluída sai dele para o `AutorDone.md`, que a IA escreve contando a solução. Toda tarefa que o usuário sugerir numa sessão entra nele na hora, para não se perder quando a sessão acaba. Erros de digitação e de transcrição de voz nele podem ser corrigidos. Explique o trabalho para ele entender: C++ e Python ele conhece; TypeScript e JavaScript, GPU, mídia e comandos do Linux pedem mais explicação. Hoje o documento pede a interface nova: janelas e abas no estilo do Emacs sobre classes virtuais (que se adaptam à rotação), o menu principal (Build again/Retry, Build, Build Config, Custom Build, Cleaner, Exec, Background, Presets, Process, Exit…), classes para um agente ver e conduzir o menu, todo subprocesso e daemon do build rastreado e encerrado no Exit, portável para Linux, Windows e proot, e nada de Qt neste projeto (uma interface QML seria outro processo).

---

## Regras duras

Cada uma existe porque já custou caro. Na sessão de 2026-12-05 um agente passou horas montando a nuvem num `termux-docker`, deixou a `main` vermelha e o usuário encerrou: "mais atrapalhou do que ajudou".

1. **Onde se compila de verdade:** no **Termux nativo** do celular (clang 23 do `~/llvm-23` + **libc++** do Termux, preset `termux`) e no workflow `maestro.yml`. O proot Fedora serve para editar, ler e rodar o menu; o build vai pelo `native` (`native sh -c "…"`). Um build no proot, com a libstdc++ do Fedora, **não prova** que compila no celular.
2. **Nada de plataforma de build nova sem perguntar.** Nenhum container, imagem, runner, preset, toolchain, triplet ou LLVM novo, nem troca de onde a nuvem roda. O usuário, 2026-12-05: "esquece termux docker".
3. **Nada de dependência nova sem perguntar:** porta do vcpkg, pacote do Termux, pacote npm, ferramenta. Tirar uma também se pergunta.
4. **Travou, pare e pergunte.** Se a correção pede mexer em algo fora do que foi pedido (o workflow, o triplet, o compilador, outro repositório), ou se a segunda tentativa falhou, explique o que viu numa mensagem curta e pergunte. Não abra um desvio por conta própria.
5. **Build sempre encadeado com `&&`:** `cmake --build … && ctest … && cmake --install …`. Um `install` depois de um build que falhou copia o binário antigo para o `~/.local/bin` e parece que deu certo.
6. **Os caches da nuvem são sagrados** (o usuário: "esse cache é muito importante"). Não apague, não renomeie a chave sem mudar os três lugares (o `key`, o `restore-keys` e o argumento do `prune-caches.sh`), não tire o salvamento depois de uma falha. Recompilar o LLVM leva horas.
7. **Push, PR e merge** (o usuário, 2026-12-05: "pode dar push sem pedir, mas se for na main faça com garantia de não quebrar o repo"):
   - Push num branch `claude/…` e PR em rascunho: sem perguntar.
   - **Na `main`, só com prova de que não quebra,** no commit exato que vai entrar: o `maestro.yml` verde nele (disparado no branch), ou o build nativo no celular com `build && ctest` passando; mais o `typescript.yml` verde se mexeu no `src/ts`. Só documentação (`*.md`) não precisa da prova. Sem a prova, vai por PR.
   - Merge de PR: pergunte, a menos que o usuário tenha pedido na conversa. Nunca force-push na `main`.
8. **Não diga que compilou sem ter compilado.** Uma sessão na nuvem (Claude na web) não roda o preset `termux`: diga o que conferiu e o que falta conferir no celular, ou deixe um handoff (abaixo).
9. **Threads são `std::jthread`.** Nada de `std::thread` nem `detach`.
10. **Dado partilhado entre threads: `Mutex` com `MAESTRO_GUARDED_BY`** (`src/core/attributes.h`, 2026-12-05, como o OwlView: "como foi feito no owlview otimize o codigo do maestro com atributos do cpp e clang23"). O clang recusa no build um membro tocado sem a trava (`-Werror=thread-safety`, `cmake/threadsafety.cmake`, que prova no configure que a análise age). A trava é a `MutexLock` (no lugar do `std::scoped_lock` e do `std::unique_lock`; o `std::condition_variable_any` espera nela, e o predicado da espera leva `MAESTRO_REQUIRES`). Uma função que devolve um erro (`std::expected`, `std::optional<std::string>`) é `[[nodiscard]]`, e quem descarta de propósito escreve `static_cast<void>(…)` com o motivo; uma referência ou um `string_view` que vive tanto quanto um parâmetro ou o objeto leva `MAESTRO_LIFETIMEBOUND`.
11. **Sem cadeias de `if`/`else`: `std::variant` e `constexpr std::array`** (o usuário, 2026-12-06: "sem esse monte de if else usa std variant e constexpr array"). Uma escolha entre casos vira dado:
    - **Nomes e o que cada um faz:** uma tabela `constexpr auto kX = std::to_array<T>({…})`, procurada com `std::ranges::find(kX, nome, &T::name)` (o `kWords` e o `kCloudWords` de `src/app/commands.cpp`, o `kRunMarks` de `src/app/github.cpp`).
    - **Estados que se excluem:** um `std::variant` de structs, cada uma com os campos só dela (o `--FORCE` mora no `PushCloud`, então não existe sem push), tratado por `std::visit(Overloaded{…})` (`src/core/overloaded.h`), que não compila se faltar uma alternativa.
    - **Linhas de um relatório ou regras de recusa:** uma tabela de pares (quando se aplica, o texto ou o motivo) com lambdas sem captura (o `Said` de `src/app/github.cpp`, o `kCloudRules` de `src/app/commands.cpp`).
    - Um `if` de guarda (um erro, uma saída antecipada) continua `if`; a regra é contra a escada de casos.

---

## Compilar e testar

No proot, a partir da raiz do repositório:

```sh
native sh -c "cmake --preset termux"   # primeira vez, ou depois de mudar presets/vcpkg.json
native sh -c "cmake --build build-termux -j 3 && ctest --test-dir build-termux -j 3 && cmake --install build-termux"
```

- **`maestro self [palavras]`** (2026-12-05, o usuário: "faz o maestro se recompilar o proprio codigo com log e fechar abrir o novo exe"): a mesma cadeia, no código do próprio maestro (`MAESTRO_SOURCE_DIR`), com o configure só sem o `CMakeCache.txt`, logada em `logs/self-<data>.log` (termina com `== exit N`, como o `maestromcp` lê). O binário em execução sai do caminho do install como `.old` (sobrescrever um executável rodando dá "Text file busy"; renomear, não) e volta se o install falhar; com tudo passando, o `execv` abre o novo com as palavras depois do `self` (`maestro self B -x`). Um agente chama `native maestro self`.
- **Um teste só:** cada tag do Catch2 é um label do ctest (`ctest --test-dir build-termux -L options`); os do GoogleTest têm o label `gtest`; `-R <regex>` filtra pelo nome. Direto: `native build-termux/maestro_tests "[menu]"` ou `native build-termux/maestro_gtests --gtest_filter='TestRunCloud.*'` (binários do Bionic: só pelo `native`).
- **Dois executáveis de teste:** `maestro_tests` (Catch2, `tests/test_*.cpp`, lógica pura) e `maestro_gtests` (GoogleTest + gmock, `tests/gtest_*.cpp`, o que roda programas contra um `Runner` falso). Arquivo novo de teste ou de `src/` entra na lista dele no `CMakeLists.txt`, pelo caminho com a pasta.
- **TypeScript** (`src/ts`): no container, Node 24 do Fedora: `cd src/ts && npm ci && npm run check && npm run build && npm test`. O `dist/` é commitado (o celular o roda no Node do Termux, sem `tsc`); o `typescript.yml` confere que ele é a saída do `tsc`.
- **Estilo:** `.clang-format` do Google (o hook formata o que o Claude edita); o clangd usa o `build-termux/`.

### O preset `termux`

- clang 23 do `~/llvm-23` (o LLVM 23.1.7 do `JoaoRoch4/termux-llvm`, execução 47572426402, desde 2026-12-06; o OwlView passou para ele no mesmo dia, e o `~/llvm-22` fica ao lado), libc++ 21 do Termux (`_LIBCPP_VERSION` 210000), vcpkg com o triplet `arm64-termux` de `triplets/` (cópia byte a byte do `~/vcpkg-triplets` do celular e do `triplets/` do OwlView: mude os três juntos; qualquer mudança no arquivo muda o hash ABI de todo port e recompila tudo).
- O `triplets/termux-toolchain.cmake` compila as bibliotecas para a API 36 (Android 16 do celular) com o `~/llvm-23` (desde 2026-12-05, o usuário: "nao esquece do vcpkg"; antes, o clang 21 do Termux), pelo caminho completo; onde ele não existe, com o clang do Termux.
- Um port que precise de ajuste para o Termux é ajustado no triplet, com `if(PORT STREQUAL "<port>")` e as três cópias juntas (a libgit2 desde 2026-12-06; o usuário tirou a regra que mandava isso para um overlay: "pode tirar a regra"), ou ganha um overlay em `ports/` (com o `VCPKG_OVERLAY_PORTS` de volta no preset) quando o ajuste não cabe em opções. No Termux a `libm.so` e a `liblog.so` só existem em `/system/lib64`, que o `find_library` do CMake não procura.
- **Trocar o LLVM** é trocar, num commit só, o `LLVM_RUN` do `maestro.yml`, o `~/llvm-<major>` do celular e o caminho do compilador no preset. Só com o pedido do usuário.

### Erros que só a libc++ dá

Um código que compila no proot (libstdc++) pode quebrar no celular. Já chegaram à `main`:

- o `rep` do `std::filesystem::file_time_type` é `__int128`: `std::to_string`/`std::format` de um `.count()` não compila. Converta antes com `duration_cast<std::chrono::nanoseconds>`.
- não há `std::chrono::clock_cast`: use `fs::file_time_type::clock::to_sys(...)`.

Ao usar algo recente da biblioteca padrão (C++23, `<chrono>`, `<format>`, `<ranges>`, `std::expected`…), confira se a libc++ 21 tem.

---

## A nuvem (`.github/workflows/maestro.yml`)

- Roda num push para a `main` que mexe no código, ou à mão: `gh workflow run maestro.yml --ref <branch>`. **Os PRs não passam por ela:** dispare-a no branch antes de dizer que um PR está verde (o check do PR é só o Claude Code Review).
- Hoje roda no `termux/termux-docker:aarch64` de um runner arm64 (`.github/termux/build.sh`), com o LLVM do celular vindo do artifact do `termux-llvm` e o mesmo preset `termux`.
- **Verde desde o `55948d0`** (execução 47613786742, 2026-12-06). Antes, o `65885c4` e o `115fc2d` ficaram vermelhos: o link do libgit2 falhava com `undefined symbol: qsort_r`, porque o CMake da libgit2 tira o `qsort_r` do header da API 36 (`check_prototype_definition` só compila, não linka), e o Bionic do termux-docker é de Android 9, sem a função. O `55948d0` desligou o `GIT_QSORT_GNU` e o `GIT_QSORT_BSD` da libgit2 no triplet (ela usa a própria ordenação; aprovado pelo usuário). O usuário mandou esquecer o termux-docker: **não troque a plataforma da nuvem sem o usuário pedir;** pergunte o que ele quer.
- **O executável** (o usuário, 2026-12-06: "faz a nuvem gerar .elf"): uma execução que compilou e passou nos testes sobe o `build-termux/maestro` como o artifact `maestro-termux-aarch64` (o ELF do Bionic e da libc++ do Termux, `RelWithDebInfo`). O zip perde o bit de execução: `gh run download <run> -R JoaoRoch4/maestro-build -n maestro-termux-aarch64 && chmod +x maestro`.
- Caches (`$RUNNER_TEMP/ci-cache`): os `.deb` do LLVM (`termux-llvm-aarch64-<run>`), a ferramenta do vcpkg, as bibliotecas do vcpkg por hash ABI e o ccache (os dois últimos podados pelo `.github/prune-caches.sh`).
  - O `actions/cache` recusa caminho com `..`, e só avisa.
  - O artifact do `termux-llvm` dura 30 dias, e o GitHub apaga um cache que ninguém restaurou em 7 dias.
  - Cache salvo na `main` vale para todo branch; o de um branch não vale para a `main`.

### Sessões na nuvem (Claude na web)

O proxy recusa os downloads de arquivo do GitHub (os ports do vcpkg falham) e o `apt.llvm.org`, então o preset `termux` não roda ali. Confira o que der com um PCH falso e o clang do Ubuntu, dispare o `maestro.yml` no branch e, para o que só o celular prova, deixe um handoff em `docs/handoff/` com o prompt pronto para o Claude Code local. A sessão local apaga o handoff no commit da correção.

---

## Pedidos em aberto

- **Build no proot e no Termux nativo, com detecção** (o usuário, 2026-12-05, depois de "esquece termux docker"): "roda no proot outra versão no termux nativo. faz um build.py para detectar qual plataforma está chamando o build do maestro". Em parte: o `87bce18` (2026-12-06) trouxe o preset `fedora` (o clang 23 do Fedora, o triplet `arm64-linux`, `build-fedora/`, instalado no `~/.local/bin` do container) e o `maestro self` que recompila o preset de onde o binário veio. **O `fedora` nunca compilou** (não há `build-fedora/maestro`): é a próxima prova. Antes de ir além, confirme com o usuário o que ele quer e onde roda cada versão.
- **A nuvem no Ubuntu, e o maestro na nuvem** (o item "!!!!" do `AutorTodo.md`, 2026-12-06: "Rodar a nuvem no ubuntu com cache e fazer um .elf. O maestro ainda não consegue fazer builds na nuvem, nem download, nem log detalhado"). O `.elf` está feito (`76960a3`). Falta tirar o `maestro.yml` do termux-docker para o Ubuntu com cache, e o maestro fazer builds, downloads e log detalhado do próprio maestro na nuvem. É uma troca de plataforma (regras 2 e 4): converse o desenho com o usuário antes, lembrando que até 2026-12-05 a nuvem era Ubuntu com libstdc++ e dois erros que só a libc++ do celular dá chegaram à `main`.
- **`maestro bc` e `maestro gh`** (`AutorTodo.md`, 2026-12-06; o gh com UI, e as abas Repo e Gh do menu): nenhum dos dois existe. O usage lista o `maestro bc` (`src/app/options.cpp`), mas a linha de comando não tem a palavra; o `maestro gh` nem está no usage. O `-g` (`src/steps/cloudstep.cpp`) e o `maestro test` (`src/app/testrun.cpp`) já falam com o GitHub e podem ser reaproveitados.
- **A pasta que recomeça quando o clang muda** (`cb2f8d0`, 2026-12-06): ainda não foi vista num build de verdade. O `build-no-op`, o `build-debug` e o `build-relwithdebinfo` do OwlView anotam o clang `22.1.8`, então o próximo build de cada um tem de mostrar a linha "…starts over" uma vez.
- **O maestro MCP** (o usuário, 2026-12-05: "faz igual no owlview e um mcp extra no programa em si mas também um sem o programa"): dois servidores. O **sem o programa** é o `maestromcp/` (Python com uv, no molde do `buildmcp` do OwlView; `maestromcp/README.md`), registrado como `maestro-standalone`: lê o que o maestro deixa no disco, compila o próprio maestro no Termux nativo e acompanha o `maestro.yml`. O **no programa** é o `maestro mcp` (`src/app/mcp.cpp`, C++, JSON-RPC pelo reflect-cpp, sem biblioteca nova), registrado como `maestro`: cada ferramenta roda o próprio maestro com as palavras que uma pessoa digitaria (`B <letras> -B`, `stop`, `test`, `change proj`), então as regras são as do programa; os testes são o `tests/gtest_mcp.cpp`. Os dois servidores ficam ao lado do `owlview-build`.
- **LLVM 23:** é o padrão desde 2026-12-05 (o usuário: "seta o llvm como padrao de build", "agora passa o termux pro 23 tbm"): o preset `termux`, o triplet, o NDK do OwlView e a nuvem dos dois. No celular, os 194 testes passaram com ele (`native maestro self`, 2026-12-06). Falta fechar o `docs/handoff/llvm23-local.md`: os tempos de um build limpo no celular no `docs/llvm23-plano.md`, e o handoff apagado no mesmo commit. O primeiro build depois da troca do triplet recompila todas as bibliotecas do vcpkg. Não troque o LLVM sem o usuário pedir.

---

## O OwlView e o `buildApk.py`

- **O maestro é a referência desde 2026-12-05:** o `buildApk.py` e o pacote `buildapk/` saíram do OwlView para `~/projects/archive/Legacy/` (o usuário: "Coloca na pasta Legacy. Dentro de archive"), congelados. Cada classe C++ daqui porta um arquivo de lá (`front.py`, `worker.py`, `boost.py`, `layout.py`, `readyapk.py`, `cleanup.py`, `checks/`, `phone/`…), e o Python ainda serve para consultar como um passo era, mas ninguém mais o muda. Uma mudança de comportamento do build é feita aqui. Leia o `CLAUDE.md` do OwlView antes de mexer num passo.
- **Os agentes do OwlView chamam `native maestro`** (o usuário, 2026-12-05: "faz funcionar o comando native maestro", "o native maestro para agentes"), sempre com a linha inteira (`native maestro B -x -B`): o `native` não tem stdin, então o menu e as perguntas travam. Funciona porque o `~/.profile` do Termux, que o `bash -l` do job lê, põe o `~/.local/bin` do Termux no fim do PATH.
- **O que o maestro lê do projeto:** o `CMakePresets.json` com herança (`Presets`), o `OWL_APP_ID` de `src/core/addresses.h` (`src/project/packages.cpp`), o `VERSION` (nome do APK em `ready-apk/`), o `run-termux.sh` e o `qml-preview.sh`, o `tests/` e o workflow `Tests` (para o `maestro test`), o `codeindex/`. Pastas de build em `build/build-<nome>` (a do dia a dia é `build/build-no-op`), logs em `logs/`.
- **Pastas que eram compartilhadas com o `buildApk.py`** (o formato continua o mesmo): as mesmas pastas de build, o mesmo vcpkg, o carimbo `.buildApk-installed`, os logs, o `<log>.pid` e o `.buildApk-boost.json` no formato do Python. O `stop` e o `unfreeze` de um agem sobre o outro. A limpeza não apaga nada enquanto um `vcpkg` roda.
- **Os testes do OwlView rodam na nuvem** (no celular são lentos e esquentam): `maestro test` usa a nuvem por padrão, `-l` roda local.
- **O MCP `owlview-build`** (`.mcp.json`, pedido do usuário) é o `../OwlView/buildmcp/server.py`: age sobre o OwlView, não sobre o maestro. Desde 2026-12-05 ele não inicia nem para builds (o `local_build` e o `local_build_stop` saíram com o `buildApk.py`); o `local_build_status` lê o log que o maestro escreve.

### Contexto do OwlView (do `CLAUDE.md` dele, 2026-12-05)

O que um passo do maestro precisa saber do projeto que compila. Na dúvida, o `CLAUDE.md` do OwlView vale mais que este resumo.

- **Pacotes:** `com.rocha.owlview` (release), `com.rocha.owlview.debug` (`-D`, Debug) e `com.rocha.owlview.reldebug` (`-X`, RelWithDebInfo), os dois últimos com a chave de debug. O `com.example.qtmediaplayer` é o app antigo (branch `legacy`), instalado ao lado com as playlists do usuário: não mexa nele. A activity é `com.rocha.owlview/.PlayerActivity` só no release; nos outros, `-n com.rocha.owlview.debug/com.rocha.owlview.PlayerActivity`.
- **Chaves:** a de release é a `~/.android/release.keystore` do Termux, com a senha em `~/.android/release.pass`, fora de qualquer repositório. Sem ela o app nunca mais atualiza. A `~/.android/debug.keystore` só assina os depuráveis. O APK da nuvem vem sem assinatura e é assinado aqui.
- **Instalação:** `adb install -r -g` (o `-g` concede as permissões do manifesto). A porta do adb vem, nesta ordem (desde 2026-12-05, o usuário: "faz o maestro salvar o próprio pair no adb e já detectar a porta sozinho depois"): do `-P`, da porta lembrada (`adb:` no `maestro.yaml` global), de uma varredura de 32768 a 65535 em 127.0.0.1 (o adbd responde ao CNXN com STLS; só no celular), do `native --adb` e do mDNS por um servidor adb do Fedora na porta 5038; o prompt só aparece num terminal de verdade. `maestro pair <código> [porta]` pareia uma vez (o Android esquece um pareamento sem uso em uns 7 dias), e o maestro nunca liga a depuração sem fio. Sem adb, o `pm install` pelo `rish`. Adb fora do ar é sempre avisado (linha, notificação e voz). Ligar a depuração sem fio derruba o Shizuku.
- **`VERSION`:** todo commit que muda o app sobe o patch. O `versionCode` é `major×1000000 + minor×1000 + patch`. O `ready-apk/<pacote>-<versão>.apk` recebe todo APK assinado (local e da nuvem), e nada apaga os antigos.
- **Toolchain do app:** Qt 6.12.1 (host e alvo da mesma versão, nunca `QT_NO_PACKAGE_VERSION_CHECK`), NDK r30 com o patch `~/android-sdk/termux-patch-ndk.sh` (troca o clang dele pelo `~/llvm-*` mais novo, o `~/llvm-23` desde 2026-12-05), minSdk 36, triplets `arm64-android36` e `arm64-termux`, vcpkg em `~/vcpkg` com a baseline do manifesto. O ninja não percebe uma troca de compilador (o wrapper do NDK tem o mesmo caminho), e o clang novo recusa o PCH do velho: desde 2026-12-06 o `CMakeStep::clean` recomeça sozinho (como o `-c`) a pasta cujo compilador anotado no `CMakeCXXCompiler.cmake` responde outra versão ao `--version` (`docs/design.md`).
- **Velocidade do build:** PCH, blocos unity (`build/<pasta>/unitybuild/`, que o `-c` preserva), ccache e o cache do ThinLTO (`<build>/thinlto-cache`). Um ThinLTO velho já gerou relocações `AARCH64_AUTH_RELR` que matam o app: `llvm-readelf -d <so> | grep AUTH` não pode imprimir nada, e o `-xc` corrige. O que limita o celular é o aquecimento, não a prioridade.
- **Nuvem do OwlView:** os testes rodam lá, nunca no celular (lentos e esquentam). O `build-apk.yml` faz o APK sem assinatura (`MediaPlayerApp-unsigned`, `-debug`, `-relDbg`), e o `--cloud` recusa uma execução vermelha. Os caches dele são tão importantes quanto os daqui.
- **Scripts do projeto ficam no projeto:** os do OwlView não chamam nada fora da pasta dele. O `.mcp.json` daqui, que aponta para o `buildmcp/` do OwlView, é a única exceção, pedida pelo usuário.
- **No celular do usuário:** nunca capture a tela nem o Termux:X11 de verdade enquanto ele pode estar usando. O `pkill -f` nativo enxerga os processos do container: mate processos de teste por um arquivo de script.
- **Prioridades do OwlView:** o `AutorTodo.md` (escrito pelo usuário) vem antes do `TODO.md`. Não edite o `AutorTodo.md` sem um pedido.

### Contexto do Image Board Helper (`JoaoRoch4/ImageBoardHelper`, 2026-12-05)

O outro projeto do usuário que conversa com o OwlView. O maestro não o compila, mas divide o celular e as ferramentas com ele.

- **O que é:** um userscript (TypeScript em `src/`, gerado num `image-board-helper.user.js` commitado) no Firefox para Android com o Violentmonkey. Manda vídeos ao app por intent (`ACTION_VIEW`, extra `S.com.example.qtmediaplayer.extra.MODE` = `play`, `download` ou `reduce`) e pelo servidor do app em `127.0.0.1:8745` (`Authorization: Bearer <token>`, sem CORS). O contrato é o `types/qtmediaplayer.d.ts` dele, copiado byte a byte em `src/ts/contract.d.ts` do OwlView: mudou um lado, muda o outro junto. Hoje o intent ainda aponta para o app antigo, `com.example.qtmediaplayer`.
- **O celular:** Oppo A5, Android 16 (ColorOS), Firefox Beta e Nightly. O container Fedora roda em proot no Termux do próprio aparelho.
- **adb e Shizuku:** o adb é o caminho principal e o `rish` (Shizuku) a reserva. O servidor adb da porta 5037 pode ser o do Termux, que não tem mDNS: a descoberta usa um servidor próprio na 5038. Depois de reconstruir o container, a chave do adb é nova e o celular a recusa até um `adb -P 5038 pair`. A porta muda quando a depuração sem fio reinicia. O ColorOS congela o Shizuku ocioso, e cada chamada do `rish` sobe uma máquina Java (de 1 a 12 s): reaproveite uma sessão aberta.
- **Ferramentas de lá que servem de modelo:** o `tools/phone-server.mts` (servidor nativo no Termux em `127.0.0.1:8730`, com token), o MCP `phone` e a sessão tmux `ibh` do Termux nativo para jobs longos. Não as chame daqui sem o usuário pedir: os scripts de um projeto ficam no projeto.
- **Comandos no celular mexem no aparelho que o usuário está usando:** pergunte antes de abrir um app ou injetar um toque.

### Regras do app (as do antigo `buildApk.py`)

Nunca desinstale o app num `INSTALL_FAILED_UPDATE_INCOMPATIBLE`, nunca use o instalador do Android, nunca assine com a chave de debug (sem a de release, a `SignStep` para) e nunca ligue a depuração sem fio.

---

## Arquitetura

- **As pastas de `src/`** (o usuário, 2026-12-06: "organiza o dir do maestro em arvore como owl"), como no OwlView: cada arquivo na pasta do seu papel, o `.h` e o `.cpp` juntos. `core/` (`MaestroBase`, os atributos, o `Runner`, o `Host`, as `Settings`, os jobs), `app/` (`Maestro`, a linha de comando, a `Session`, as `Queries`, o `Reporter`, `maestro test`, `self` e `mcp`), `run/` (o `Front`, o `Worker`, o `RunLog`, os `Runs`), `project/` (o projeto, os presets, os alvos, os pacotes, o `build/`), `steps/` (os `*Step`), `checks/` (o lint), `phone/` (adb, rish, boost, os passos do aparelho), `ui/` (o menu, o `MenuModel`, a `TerminalUi`, a `BuildView`). Na raiz ficam o `main.cpp`, o `PCH.h` e o `tls_align.cpp`; o `ts/` continua onde estava. **Os includes continuam planos** (`#include "x.h"`): toda pasta é um diretório de include (`cmake/sourcedirs.cmake`), então nenhum header pode repetir o nome de outro, e o configure para se dois repetirem ou se uma pasta nova com headers não estiver na lista. Pasta nova entra em `cmake/sourcedirs.cmake`. Os namespaces ainda não acompanham as pastas (todo o código está em `maestro::`). O `docs/file-index.md` lista todos os arquivos versionados por pasta: regenere-o ao adicionar ou remover arquivos.
- **Alvos** (`CMakeLists.txt`): `maestro_core` (passos, adb, linha de comando, logs), `maestro_ui` (menu e `TerminalUi`), `maestro_app` (`Maestro`, `Queries`, `Session`, `TestRun`) e o executável `maestro`. Todo executável linka o `maestro_tls_align` (o Bionic quer TLS alinhado a 64; `src/tls_align.cpp`).
- **Um header externo só, o `<PCH.h>`.** Include novo da std, do POSIX ou do vcpkg entra em `src/PCH.h` com `// IWYU pragma: export`; header do próprio maestro nunca entra. Biblioteca nova é linkada pelo `maestro_pch`, para as definições (o `CPPHTTPLIB_OPENSSL_SUPPORT`) serem as mesmas em todo alvo que reaproveita o PCH.
- **Unity build** (o usuário, 2026-12-06: "depois organiza um unity build"): o `cmake/unity.cmake`, como o do OwlView, mas em CMake puro (sem o Python dele), junta os `.cpp` de `maestro_core`, `maestro_ui` e `maestro_app` em blocos, pasta por pasta, de até 32 KB e 8 arquivos (`<build>/unity-blocks.txt` lista os blocos; `-DMAESTRO_UNITY=OFF` desliga). Os arquivos de um bloco viram uma unidade de tradução só: **os nomes locais de arquivo (namespace anônimo, `static`, `constexpr`, `using` de namespace) não podem repetir dentro de uma pasta**, e nada de `#define` nem `using namespace` num `.cpp`. Os testes ficam fora dos blocos (os ajudantes deles se repetem de arquivo em arquivo). O `compile_commands.json` só lista os `unity_*.cxx`; o clangd deduz o comando de um membro a partir deles.
- **Bibliotecas ainda sem uso** (curl, SQLite, libgit2 com libssh2, cpp-httplib), para os planos do usuário (GitHub, online, downloads, ponte de debug, MCP). Só o `tests/test_libraries.cpp` as chama. Motivos no `docs/design.md`.
- **Classes:** o `main.cpp` tem uma instância e uma chamada, `Maestro::run()`, que devolve o código de saída (2 numa recusa, que o buildmcp lê; 130 no Ctrl+C; senão, o dos passos). Toda classe deriva da `MaestroBase` vazia (`src/core/maestrobase.h`), menos structs e value types com `==` padrão. As perguntas e o menu rodam numa `jthread`, o spinner noutra, o trabalho na principal.
- **Linha de comando** (`src/app/commands.h`, `src/app/options.cpp`): várias palavras numa linha, cada uma com as suas letras (`maestro B -x test`, `change proj -C <pasta>`, `again -L`, `tail`, `stop`). As letras do build são as do `buildApk.py`.
- **Fluxo de um build:** o `Front` (`src/run/front.cpp`) roda no terminal do proot, abre o log (`RunLog`: `logs/buildApk-<preset>-<data>.log`, os 20 mais novos, com o `<log>.pid`), faz o que precisa do terminal e lança o worker pelo `native` (`maestro step worker <opções> --native-rerun --run-log <log>`). O `native` não tem stdin, por isso menu e prompts ficam no proot. O worker (`src/run/worker.cpp`) roda cada passo como subprocesso `maestro step <nome> …`, no mesmo log; a lista está no `kUsage` de `Session::run_one` (`src/app/session.cpp`), e cada passo é uma classe `*Step`. Primeiro Ctrl+C para o worker (e desfaz o boost); o segundo, ou `background`, deixa ele seguir.
- **Tudo o que é externo passa pelo `Runner`** (`src/core/process.h`); o `SystemRunner` é o de verdade, e os testes usam um `FakeRunner` do gmock. Nenhum teste roda programa de verdade nem sinaliza processo real. Passo novo segue esse padrão.
- **Projeto compilado** (`src/project/project.h`): `$MAESTRO_PROJECT`, senão o lembrado em `$XDG_CONFIG_HOME/maestro/maestro.yaml` (gravado por `maestro change proj -C <pasta>`). O `find_project` pula a pasta do próprio maestro. O `.maestro.yaml` na raiz do projeto guarda os argumentos do último build. Configurações em YAML pelo reflect-cpp.
- **Celular ou PC** (`Host::on_pc()`, `phone_access()`): no PC os presets `pc-*` rodam o worker ali mesmo, sem `native`, bateria nem boost. No celular, o shell do Android vem do adb, com o `rish` de reserva (`src/phone/phone.h`).
- **Decisões e intenção:** `docs/design.md`. Leia antes de mudar comportamento e atualize-o ao decidir algo.
