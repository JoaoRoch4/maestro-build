# maestro: o buildApk em C++, com menu de setas e toque

*(Até 2026-12-01 o `buildInteractive/`, com o lançador `./build`; renomeado a pedido do usuário: "deixa o executável só maestro", "renomeia o dir pra maestro também".)*

Data: 2026-11-17. Pedido do usuário, por voz.

## Intenção

Um subprojeto C++ em `maestro/`, na raiz do QtMediaPlayer, que:

- com argumentos, aceita os mesmos do `./buildApk.py` (as mesmas letras, que se combinam, e os mesmos nomes longos) e também **palavras soltas, como o CMake** (pedido do usuário: `./build -b max log`, hoje `maestro -b max log`): um nome longo sem os traços, inteiro ou por um começo único, com o valor depois dele ou depois de `=`;
- sozinho, sem argumentos, abre no terminal do Termux um menu com as opções do build, navegável pelas setas (a fileira extra de teclas do Termux) e por toque (o Termux manda os toques como cliques de mouse quando o programa liga o rastreamento de mouse);
- **roda o build ele mesmo, no Termux nativo**, sem o Python e sem o proot (pedido do usuário: "o próprio código em C++ rode diretamente no Termux os comandos de build e o resto sem precisar do proot");
- no proot só desenha o menu e repassa a execução ao binário nativo pelo `native` (que não tem stdin, por isso o menu fica do lado do proot);
- fala com o adbd do celular pelo protocolo do adb sobre TLS, com o **BoringSSL** do vcpkg (pedido do usuário), sem o binário `adb`;
- guarda as escolhas do menu com o **reflect-cpp** (pedido do usuário).

## Abordagens consideradas

1. **Só um menu que chama o `buildApk.py`.** Pouco código, nenhuma lógica duplicada. Recusada pelo usuário: ele quer o C++ fazendo o build.
2. **Um porte do `buildapk/` para C++, em etapas** (escolhida). O `buildapk/` tem umas 3.900 linhas, então o porte vai por etapas. Cada etapa fica completa no que cobre. Uma opção ainda não portada aparece desativada no menu e é recusada na linha de comando com uma mensagem que aponta para o `./buildApk.py`. Ela nunca é ignorada em silêncio, nem repassada ao Python escondido.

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
- **Testes:** primeiro, com o doctest, para a lógica pura: o parser, as regras, o alvo, os presets, os pacotes do adb, o shell v2, o mDNS e as configurações. Um teste do ctest compara a tabela de opções com o `buildapk/cli.py`, para pegar a próxima opção nova.

## Como é feito (decisões do Claude)

- **Dois presets, como no `native-run`:**
  - `termux` em `build/`: o clang do Termux, triplet `arm64-termux`, com a feature `adb` do manifesto (BoringSSL);
  - `fedora` em `build-fedora/`: o gcc do Fedora, triplet `arm64-linux`, só o menu.
- **vcpkg.json:** `ftxui`, `reflectcpp` e `doctest`, mais a feature `adb` → `boringssl`. A baseline é a do `~/vcpkg` do Termux, a mesma do vcpkg do Fedora. O port do `boringssl` pede o Go: o usuário instalou o `golang` do Termux.
- **O adb próprio:**
  - `CNXN` → `STLS` → TLS 1.3 com um certificado autoassinado gerado da `~/.android/adbkey` do Termux (o adbd confere a chave pública, que já está pareada);
  - `AUTH` por assinatura para o modo TCP sem TLS;
  - `shell,v2,raw:` para os comandos, `exec:cmd package install -S` para instalar.
  - A porta vem, nesta ordem, do `-P`, da última que funcionou (nas configurações), do `native --adb` e da consulta mDNS (`_adb-tls-connect._tcp`).
- **As configurações** ficam em `.maestro.json` na raiz (ignorado pelo git), lido pelos dois lados: as opções marcadas, os valores e a última porta do adb.
- **O executável:** um nome só, `maestro` (`maestro/build/maestro`; o usuário, 2026-12-01: "deixa o executável só maestro"). Ele não disputa nome com a pasta `build/` do app, que fica onde está: o `build-standard/` de 2026-11-17 só existia para liberar o `./build` e nunca foi feito.
- **O PC:** fica para depois. No PC, o binário manda usar o `./buildApk.py`.
