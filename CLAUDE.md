# CLAUDE.md

Este arquivo orienta o Claude Code (claude.ai/code) ao trabalhar com o código deste repositório.

O `maestro` é o `buildApk.py` do OwlView reescrito em C++23. Ele compila, assina e instala o APK do projeto lembrado. Sem argumentos, abre um menu FTXUI que funciona pelas setas e pelo toque. Tem um cliente adb próprio sobre TLS, com OpenSSL. A intenção, as etapas do porte e cada decisão (com o pedido do usuário que a motivou) estão em `docs/design.md`; leia-o antes de mudar o comportamento e atualize-o quando decidir algo. Desde 2026-12-05 tudo é C++: a ponte `py/` saiu, e o maestro **nunca** chama o `./buildApk.py`.

## O OwlView e o `buildApk.py`

O maestro compila o projeto lembrado, que hoje é o `~/projects/OwlView` (o player Qt Quick `com.rocha.owlview`). Leia o `CLAUDE.md` do OwlView e o `buildapk/CLAUDE.md` dele antes de mexer num passo.

- **A referência é o Python do OwlView:** o `buildApk.py` é só o lançador, e o código está no pacote `buildapk/` (uma classe por arquivo: `front.py`, `worker.py`, `boost.py`, `layout.py`, `readyapk.py`, `cleanup.py`, `checks/`, `phone/`…). Cada classe C++ daqui é o porte de um desses arquivos, com a mesma ordem dos passos, as mesmas condições e as mesmas mensagens. O `buildApk.py` continua em uso, e quando ele muda no OwlView (ex.: o layout `build/`, o `ready-apk/` e a limpeza, em 2026-12-03 e 2026-12-04), o maestro porta a mudança. Para saber o que um passo deve fazer, leia o arquivo Python correspondente.
- **O que o maestro lê do projeto:**
  - o `CMakePresets.json`, com a herança, pela classe `Presets`: o vcpkg, os triplets, o ambiente e o `binaryDir`;
  - o `OWL_APP_ID` de `src/core/addresses.h` (`src/packages.cpp`): o pacote que ele instala e abre;
  - o `VERSION`, que dá o nome do APK em `ready-apk/`;
  - o `run-termux.sh` e o `qml-preview.sh`, para o Termux:X11;
  - o `tests/` e a execução `Tests` (`tests.yml`) do GitHub, para o `maestro test`;
  - o `codeindex/`, para o índice depois de um build bom.

  As pastas de build ficam em `build/build-<nome>` (a do dia a dia é a `build/build-no-op`), e os logs em `logs/`.
- **Pastas compartilhadas:** o maestro e o `buildApk.py` usam as mesmas pastas de build, o mesmo vcpkg e o mesmo carimbo `.buildApk-installed`. A limpeza não apaga nada enquanto um `vcpkg` roda, porque o outro pode estar usando.
- **O `native`** (`~/projects/native-run`): o front lança o worker com ele. O `native` não tem stdin, por isso o menu e os prompts ficam do lado do container. O `native --adb` dá a porta do adb.
- **Os testes do OwlView rodam na nuvem**, porque no celular são lentos e esquentam o aparelho; por isso `maestro test` usa a nuvem por padrão (`-l` roda local). O `buildmcp/` do OwlView (o MCP `owlview-build`) lê o código 2 de uma recusa.

## Build e testes

O binário de verdade é o do **Termux nativo** (preset `termux`: o clang 22 de `~/llvm-22`, a **libc++** e o vcpkg com o triplet `arm64-termux` de `triplets/`, cópia byte a byte do `~/vcpkg-triplets` do celular, e os overlays de `ports/`, em `build-termux/`). O triplet não muda; um port que precise de ajuste para o Termux ganha um overlay em `ports/` (o `quickjs-ng`, por causa da `libm` que só existe em `/system/lib64`). No proot, rode pelo `native` e sempre com `&&`. Um `cmake --install` depois de um build que falhou copia o binário antigo para o `~/.local/bin` do Termux:

```sh
native sh -c "cmake --preset termux"   # só na primeira vez, ou depois de mudar os presets
native sh -c "cmake --build build-termux -j 3 && ctest --test-dir build-termux -j 3 && cmake --install build-termux"
```

- **Um teste só:** cada tag do Catch2 é um label do ctest (`ctest --test-dir build-termux -L options`); os do GoogleTest têm o label `gtest`; `-R <regex>` filtra pelo nome. Direto: `build-termux/maestro_tests "[menu]"` ou `build-termux/maestro_gtests --gtest_filter='TestRunCloud.*'`. São binários do Bionic: rode-os pelo `native`.
- **Dois executáveis de teste, cada um com o seu `main`:** `maestro_tests` (Catch2, `tests/test_*.cpp`, a lógica pura) e `maestro_gtests` (GoogleTest com gmock, `tests/gtest_*.cpp`, o que roda programas contra um `Runner` falso). Um arquivo de teste novo entra na lista dele no `CMakeLists.txt`, assim como um `.cpp` novo em `src/`.
- **A nuvem** (`.github/workflows/maestro.yml`, que chama o `.github/termux/build.sh`) usa as ferramentas do celular, como o `build-termux.yml` do OwlView. Ela roda no `termux-docker` aarch64 de um runner arm64, com os pacotes do Termux (`.github/termux/packages.txt`), o vcpkg no commit do celular e o **mesmo preset `termux`**, sem mudar nada. O LLVM do preset é o do celular: os `.deb` da execução `LLVM_RUN` do `JoaoRoch4/termux-llvm`, desempacotados pelo `.github/termux/extract.sh` (cópia do de lá) em `~/llvm-<major>`, como no celular. Um passo confere que o `_LIBCPP_VERSION` é 210000, o da libc++ do Termux.
  - Ela só roda num push para a `main` (ou à mão, `gh workflow run maestro.yml --ref <branch>`): os PRs não passam por ela.
  - **Os caches são o que a deixa rápida:** o LLVM (compilado uma vez pelo `termux-llvm`, horas, e guardado aqui pela chave `termux-llvm-aarch64-<run>`), a ferramenta do vcpkg, as bibliotecas do vcpkg pelos hashes ABI e o ccache, os dois últimos podados pelo `.github/prune-caches.sh`. Ao mudar um prefixo de chave, mude-o nos três lugares de cada cache: o `key`, o `restore-keys` e o argumento do `prune-caches.sh`. O artifact do `termux-llvm` dura 30 dias, e o GitHub apaga um cache que ninguém restaurou por 7 dias: sem os dois, o LLVM precisa ser compilado de novo.
  - **Trocar o LLVM** é trocar o `LLVM_RUN` do workflow, o `~/llvm-<major>` do celular e o caminho do compilador no preset, juntos, num commit só.
- **Erros que só a libc++ dá** (até 2026-12-05 a nuvem compilava no Ubuntu com a libstdc++, e estes chegaram à `main`):
  - o `rep` do `std::filesystem::file_time_type` é `__int128`, e o `std::to_string`/`std::format` de um `.count()` dele não compila: converta antes com `duration_cast<std::chrono::nanoseconds>`;
  - a libc++ 21 do Termux não tem o `std::chrono::clock_cast`: use `fs::file_time_type::clock::to_sys(...)`.
- **TypeScript** (`src/ts`, como o do OwlView): roda no container, com o Node 24 do Fedora: `cd src/ts && npm ci && npm run check && npm run build && npm test`. O `dist/` é commitado (o maestro vai rodá-lo no quickjs-ng, sem o Node), e a nuvem confere que ele é a saída do `tsc` (`.github/workflows/typescript.yml`, com os seus próprios caminhos; o `maestro.yml` ignora o `src/ts/**`).
- **Estilo e clangd:** o `.clang-format` é um `-dump-config` do estilo Google (o hook formata o que o Claude edita). O `.clangd` aponta para `build-termux/`, cujos caminhos `/data/data/com.termux/…` também existem no container.

## Arquitetura

- **Alvos** (`CMakeLists.txt`): `maestro_core` (tudo o que não usa o terminal: os passos, o adb, a linha de comando, os logs), `maestro_ui` (o menu e a `TerminalUi`), `maestro_app` (`Maestro`, `Queries`, `Session`, `TestRun`) e o executável `maestro`. Todo executável linka o `maestro_tls_align` (o Bionic quer o TLS alinhado a 64; veja `src/tls_align.cpp`).
- **Um header de fora só:** todo módulo inclui `<PCH.h>` e nenhum header externo direto. Um include novo da biblioteca padrão, do POSIX ou do vcpkg entra em `src/PCH.h` com `// IWYU pragma: export`; um header do próprio maestro nunca entra. O PCH compila uma vez no `maestro_core` e é reaproveitado (`REUSE_FROM`); os testes têm o deles (`MAESTRO_PCH_TESTS`). Uma biblioteca nova é linkada pelo `maestro_pch`, para que as definições dela (o `CPPHTTPLIB_OPENSSL_SUPPORT` do httplib) sejam as mesmas em todo alvo que reaproveita o PCH.
- **Bibliotecas ainda sem uso** (2026-12-05, para os planos do usuário: GitHub, online, downloads, a ponte de debug e o MCP para os agentes): curl, SQLite, libgit2 (com a libssh2), cpp-httplib e quickjs-ng. Por enquanto só o `tests/test_libraries.cpp` as chama. Os motivos estão no `docs/design.md`.
- **O MCP de build do OwlView** (`.mcp.json`, o pedido de 2026-12-05 "faz um link do build mcp do owlview"): o `owlview-build`, o `../OwlView/buildmcp/server.py` pelo `uv`. Ele age sobre o OwlView e os workflows dele, não sobre o maestro. É a exceção, pedida pelo usuário, à regra de que os scripts de um projeto ficam no projeto.
- **Classes:** o `main.cpp` tem uma instância e uma chamada (`Maestro::run()`, que devolve o código de saída: 2 numa recusa, que o buildmcp lê; 130 no Ctrl+C; senão, o dos passos). Toda classe deriva da `MaestroBase` vazia (`src/maestrobase.h`), menos os structs e os value types com `==` padrão. Toda thread é um `std::jthread`: as perguntas e o menu rodam numa, o spinner noutra, e o trabalho fica na principal.
- **A linha de comando** (`src/commands.h`, `src/options.cpp`): várias palavras de comando numa linha só, cada uma com as suas letras (`maestro B -x test`, `change proj -C <pasta>`, `again -L`, `tail`, `stop`). As opções do build mantêm as letras do `buildApk.py`.
- **O fluxo de um build:** o `Front` (`src/front.cpp`) roda do lado do terminal e do container. Ele abre o log da execução (`RunLog`: `logs/buildApk-<preset>-<data>.log` do projeto, os 20 mais novos, com o `<log>.pid`), faz o que precisa do terminal (o pyright, a nuvem pelo `gh`, o prompt da porta do adb) e lança o worker pelo `native`, com `maestro step worker <opções> --native-rerun --run-log <log>`. O worker (`src/worker.cpp`) se solta do terminal e roda cada passo como um subprocesso `maestro step <nome> …`, todos no mesmo log; o front acompanha esse log. A lista dos passos e dos argumentos de cada um é o `kUsage` de `Session::run_one` (`src/session.cpp`), e cada passo é uma classe `*Step`. O primeiro Ctrl+C para o worker (e desfaz o boost); o segundo, ou o `background`, deixa ele seguir sozinho.
- **Tudo o que é externo passa pelo `Runner`** (`src/process.h`: `run`, `capture`, `stream`, `start`, `sleep`), e o `SystemRunner` é o de verdade. Os testes trocam o `Runner` por um `FakeRunner` do gmock, e a `KotlinDaemons` recebe o `/proc` e o `kill` como parâmetros: nenhum teste roda um programa de verdade nem sinaliza um processo real. Siga esse padrão num passo novo.
- **O projeto compilado** (`src/project.h`, `Session::enter_project`): o `$MAESTRO_PROJECT`; senão, o projeto lembrado em `maestro/maestro.yaml` de `$XDG_CONFIG_HOME` (ou `~/.config`), que o `maestro change proj -C <pasta>` grava. O `find_project` pula a própria pasta do maestro (`MAESTRO_SOURCE_DIR`), que tem presets e `.git` mas não é um projeto. O `.maestro.yaml` na raiz do projeto guarda os argumentos do último build dali. As configurações são YAML pelo reflect-cpp.
- **Celular ou PC** (`Host::on_pc()`, `phone_access()` em `src/session.cpp`): no PC, os presets `pc-*` rodam o worker ali mesmo, sem o `native`, sem a bateria e sem o boost. No celular, o shell do Android vem do adb, com o `rish` de reserva (`phone_shell`, `src/phone.h`).
- **Compatível com o `buildApk.py`:** os mesmos logs, o mesmo `<log>.pid` e o `.buildApk-boost.json` no formato do Python. O `stop` de um para a execução do outro, e o `unfreeze` de um desfaz o boost morto do outro.

## Regras do projeto

- Nunca desinstale o app num `INSTALL_FAILED_UPDATE_INCOMPATIBLE`, nunca use o instalador do Android, nunca assine o app com a chave de debug (sem a chave de release, a `SignStep` para) e nunca ligue a depuração sem fio.
- Os comentários e a documentação do código ficam em inglês; quando citam um pedido do usuário, levam a data e as palavras dele em português. Os commits recentes e o `docs/design.md` estão em português.
- As sessões na nuvem trabalham na branch `claude/project-thread-sgjqmo`, que vira PR para a `main`. Elas não compilam com a libc++ do Termux: quando precisam de um build local, deixam um handoff em `docs/handoff/`, que a sessão local apaga no commit da correção.
