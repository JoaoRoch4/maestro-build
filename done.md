# DONE

O que os agentes concluíram, com o commit e a prova; o mais novo em cima. O que falta fazer está no `Todo.md` (dos agentes) e, antes de tudo, no `AutorTodo.md` (do autor), cujas tarefas concluídas vão para o `AutorDone.md`. Os itens de 2026-12-05 e os do começo de 2026-12-06 foram tirados das mensagens dos commits.

## 2026-12-06

- [x] **Sai o termux-docker; a nuvem no Ubuntu arm64 com cache e o `.elf`** (o usuário: "deleta tudo relacioado a termux docker", "refaz na nova"; `905885d`, `f17fc3b`; no OwlView, `ca37797`). O `maestro.yml` compila o preset `fedora` num `ubuntu-24.04-arm` com o clang 23 do `apt.llvm.org` e a libstdc++ 14, com caches do apt, do vcpkg por hash ABI e do ccache (o `llvm-apt.sh` e o `apt-install.sh` voltaram do `5c6ab41`), e sobe o `maestro-linux-aarch64`, que roda no proot. Saíram o `.github/termux/`, o `build-termux.yml` do OwlView, o `-tg` (recusado) e os 15 caches `termux-*` (4,1 GB, a pedido do usuário). As recusas das letras viraram a tabela `kOptionRules` e o `target_for` as tabelas `kPicks`/`kAllBuilds` (regra 11: "vc ta enchendo o codigo de if"). O `maestromcp` perdeu a regra do `qsort_r`. Os triplets não mudaram (recompilar o vcpkg no celular leva mais de 3 horas). Prova: `native maestro self` com 200/200 e o `maestro.yml` verde no `f17fc3b` (47671721946; a 47670623254 falhou no `| std::ranges::to` com a libstdc++ 14). O `test_no_project` do `maestromcp` já falhava antes.

- [x] **Uma pasta de build recomeça sozinha quando o clang muda** (o usuário: "por que -x e -A nao funcuonam", e depois "sim"; `cb2f8d0`). O `clang++` do NDK é um wrapper que o `termux-patch-ndk.sh` aponta para o `~/llvm-*` mais novo: na troca do 22 para o 23 o caminho e a linha de comando ficaram iguais, o ninja não refez nada (`ninja -n -d explain`: "no work to do"), e o clang 23 recusou os PCHs do 22 no `build-max`, no `build-debug` e no `build-relwithdebinfo` do OwlView (`uses an older format that is no longer supported`). Antes de cada alvo, o `CMakeStep::clean` pergunta ao compilador anotado no `CMakeCXXCompiler.cmake` (`--version`) e, se a versão do clang mudou, esvazia a pasta como o `-c` (a `unitybuild/` fica); sem resposta, nada se apaga. O `configured_compiler()` (`src/project/compiler.cpp`) também escolhe o `~/llvm-<major>` do `-C`. Prova: `native maestro self` com 200/200 testes no celular (três novos em `tests/gtest_cmakestep.cpp`), `maestro.yml` 47666257300 verde, `clangd --check` sem diagnóstico. **Falta conferir:** o primeiro build real numa pasta antiga (o `build-no-op` ainda anota `22.1.8`) tem de mostrar a linha "…starts over".
- [x] **A sondagem do pthread do CMake não conta como erro** (o usuário: "ignora esse erro do pthreads que é rigistrado como erro"; `8614e21`). `-- Performing Test CMAKE_HAVE_LIBC_PTHREAD - Failed` é o FindThreads descobrindo que a libc do Android tem o pthread dentro; a tela do build a pintava de vermelho e somava um erro. Uma linha `-- Performing Test ` é a resposta de uma sondagem, e o `LineColor::kind()` a deixa comum (`tests/test_linecolor.cpp`).
- [x] **A nuvem sobe o executável** (o usuário: "faz a nuvem gerar .elf"; `76960a3`): o `maestro.yml` sobe o `build-termux/maestro` como o artifact `maestro-termux-aarch64` quando o build e os testes passam (21,9 MB zipado na 47666257300). O zip perde o bit de execução: `gh run download <run> -R JoaoRoch4/maestro-build -n maestro-termux-aarch64 && chmod +x maestro`. Esse artifact saiu com o termux-docker no mesmo dia (acima): hoje é o `maestro-linux-aarch64`.
- [x] **O `AutorTodo.md` e a regra 11 do `CLAUDE.md`** (sem cadeias de `if`/`else`: `std::variant` e `constexpr std::array`) no repositório (`5a7d310`).
- [x] **`sign` e `install` aceitam os APKs da nuvem; o preset `fedora`; o `maestro self` pela plataforma** (`87bce18`).
- [x] **O `.clangd` com o alvo do Termux** (`android24`), para o clangd ler a libc++ (`dea7ec2`).
- [x] **Unity build:** blocos por pasta, em CMake puro (`cmake/unity.cmake`; `e45c5a5`).
- [x] **O `.clang-format`:** o dump do Google do clang-format 23.1.5 (`f5afed7`).
- [x] **`src/` em árvore como o OwlView, e o `docs/file-index.md`** (`03cb538`).
- [x] **O `AutorTodo.md` e o `Todo.md`:** o documento do autor e o dos agentes (`d93520e`).
- [x] **A nuvem verde de novo** (`55948d0`, execução 47613786742): a libgit2 sem o `qsort_r` (`GIT_QSORT_GNU`/`GIT_QSORT_BSD` desligados no triplet), que o Bionic do termux-docker não tem; e o teste do `maestro self` no Termux.

## 2026-12-05

- [x] **O triplet `arm64-termux` no LLVM 23** (`~/llvm-23`, como o do OwlView; `115fc2d`) e **o maestro no LLVM 23.1.7** (`termux-llvm`, execução 47572426402; `28f6332`).
- [x] **Atributos do clang:** thread-safety, `nodiscard` e `lifetimebound` (`2209e2e`).
- [x] **`maestro self`:** recompila o próprio código, com log, e abre o novo (`834d417`).
- [x] **adb:** o maestro pareia uma vez e acha a porta sozinho (`206db58`).
- [x] **A tela do build:** segundos e fase em cada linha, cortada na largura, e o cronômetro no chão (`952d16d`).
- [x] **Os dois MCPs:** o `maestro mcp` dentro do programa (`591e7c6`) e o `maestromcp/` sem o programa, no molde do `buildmcp` (`de838ac`).
- [x] **Tudo em C++, o `py/` sai:** o front e o worker (`c74a116`), a nuvem (`maestro step cloud`; `48b2dcf`), as verificações (`maestro step lint` e `pyright`; `caf0b95`), a bateria, o free-memory e o Termux:X11 (`0d7a1f7`).
- [x] **A nuvem no termux-docker, com o LLVM do celular e o preset `termux`** (`1cbff74`), depois de a libc++ do Termux quebrar duas vezes o que o Ubuntu aceitava (`ae624d9`); o TypeScript no Node do Termux, sem o quickjs-ng (`6020ced`).
- [x] **O `CLAUDE.md` reescrito** com as regras duras da sessão (`914ae39`, `1686620`).
