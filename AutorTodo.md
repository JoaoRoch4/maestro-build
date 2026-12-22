# AutorTodo

Nota: este documento é feito pelo autor do projeto e não deve ser editado por IA, a não ser quando for pedido: aí sim o agente escreve, seja por pedido explícito, seja para excluir uma tarefa e movê-la para o AutorDone.md. O documento AutorDone já é escrito por IA para descrever como foi a solução.

Este documento tem prioridade sobre o TODO feito por agentes. Caso falte alguma meta no documento gerado por IA, ou haja inconsistência, as metas devem também ser escritas no documento da IA; e, se houver alguma inconsistência de prioridade ou de meta, vale o que está escrito neste documento, e apague no da IA.

## João

- Por ser escrito por um humano, esse documento pode conter erros de português ou da transcrição de texto por voz. Caso seja encontrado um erro assim, pode corrigir. E também é comum eu digitar errado. Não sou uma máquina, sou apenas um ser humano.
- Explique a sua tarefa de um modo em que eu possa entender, porque muitas vezes o agente trabalha em um framework que eu não entendo, ou que ainda estou aprendendo, como é o caso do Qt e do QML; então uma explicação é sempre boa, no sentido de ensinar. Também deixe comentários no código explicando o que esse código faz e como.
- Também tenho pouco conhecimento em TS e JS, por isso num código nessas línguas eu vou precisar de mais explicação; já Python eu conheço bastante, então a explicação pode ser mais complexa. E C++ dispensa comentários, né. Mesmo assim explique, principalmente se o caso for Vulkan, OpenGL, libplacebo, que aí eu vou precisar realmente de muita explicação. Também de muita explicação sobre programação de GPU em geral, que é uma coisa de que eu quase não sei nada, principalmente Vulkan, ou programação de vídeo, que eu acho uma coisa extremamente complexa, principalmente o que usa FFmpeg, MPV e libplacebo. Áudio também sei muito pouca coisa. Bibliotecas de terceiros, como reflect-cpp e MPV, stb, imgui. Mídia em geral é um campo completamente novo para mim ainda.
- E, se puder, explique também um pouco dos comandos do Linux.
- Toda vez que um agente cria uma lista de tasks em que eu sugerir a tarefa em si, a tarefa deve ser imediatamente anotada neste documento. Quando eu decido terminar a sessão, o que ficou para trás, que eu pedi muitas vezes, é perdido; então anotem aqui, se possível.

Bom trabalho.

## agora

- Terminar o MCP do maestro com interface (22 dez 2026: "termina o mcp do maestro com interface"): a aba **Mcp** (abaixo, em "interface"), com a lógica também em C++ WebAssembly ("usa c++ webassembly tbm"; perguntado, "só a lógica em wasm") e com o valor de variáveis exposto aos agentes com segurança ("e também para ajudar a expor o valor de variáveis para os agentes com segurança"; perguntado quais, "os dois": as dos MCP e as do maestro). No trabalho, o clangd e o clang-repl ("não esquece do clangd e repl no trabalho").
  - *(IA, 22 dez 2026: desenho em `docs/superpowers/specs/2026-12-22-aba-mcp-design.md` e plano em `docs/superpowers/plans/2026-12-22-aba-mcp.md`, no branch `claude/mcp-tab`.)*

- Build na nuvem: disparar todos de uma vez em vez de fazer fila (22 dez 2026: "e quando for build na nuvem faz o maestro disparar todos todos de uma vez em vez de fazer fila").

- Fazer o maestro alinhar o APK para 16 e 4 antes de assinar: `zipalign -P 16 4` (20 dez 2026: "faz o maestro alinhar o apk pra 16 4").
  - *(IA, 20 dez 2026: feito no branch `claude/zipalign-16k`; falta a prova nativa (`native maestro self test`) para entrar na `main`.)*

- O maestro aberto direto no container Fedora (sem o `native`) não compila o APK: o vcpkg para na detecção do compilador do triplet `arm64-termux`, porque o ambiente do container não tem `PREFIX`, e o CMake 4.5.2 do Termux lê `$PREFIX/include/android/api-level.h` (20 dez 2026: "faz a correção no maestro").

- **!!!!** O maestro ainda não consegue fazer builds na nuvem, nem download, nem log detalhado.
  - *(IA, 6 dez 2026: o começo deste item, "Consertar a merda que agente fez com termux docker. Rodar a nuvem no ubuntu com cache e fazer um .elf", está feito e foi para o AutorDone.md. Falta o que está acima: é o `maestro bc` e o `maestro gh`, mais abaixo.)*

- Fazer o código do maestro compilar para um .so, e o maestro compilar a si mesmo e só fechar para linkar depois de linkar um exe que prova que funciona (6 dez 2026).

- Ajustar as cores no Windows, para o futuro (9 dez 2026): se a pessoa não estiver usando o PowerShell ou o Terminal do Windows, o build sai todo sem cor, só no padrão; e fazer os ajustes chamando as funções do windows.h e do WinRT quando estivermos num ambiente Windows.
  - *(IA, 9 dez 2026: no Windows o termcolor usa por padrão o modo antigo do console, que só conhece as 16 cores com nome, e nele as cores RGB (`color<r,g,b>`, `on_color<r,g,b>`) não escrevem nada, sem erro; o fundo pelo tempo da linha nova depende delas. O caminho: no começo, `GetConsoleMode` e `SetConsoleMode` com `ENABLE_VIRTUAL_TERMINAL_PROCESSING` (do windows.h) ligam os códigos ANSI no console do Windows 10 em diante, e o termcolor compila com `TERMCOLOR_USE_ANSI_ESCAPE_SEQUENCES`; se o console recusar, a tela usa a `PlainLook`, sem cor. O WinRT não tem API de console; o que ele pode trazer, a ver no porte.)*

- Fazer o build do maestro no proot Fedora (6 dez 2026).
  - *(IA, 6 dez 2026: o preset `fedora` existe desde o `87bce18`. Ele compilou pela primeira vez na nuvem nova, no Ubuntu, e o `.elf` de lá roda no proot; no próprio proot ainda não compilou: não há `build-fedora/maestro`.)*

- Escrever o `maestro gh` e o `maestro bc` (buildcloud), que o usage lista mas nunca existiram; o gh vai ter UI (6 dez 2026).
  - *(IA, 6 dez 2026: nenhum dos dois existe ainda. O usage lista o `maestro bc` (`src/app/options.cpp`), mas a linha de comando não tem a palavra; o `maestro gh` nem aparece no usage. O que já fala com o GitHub: o `-g` (`src/steps/cloudstep.cpp`: acha ou dispara a execução, acompanha e baixa o artifact) e o `maestro test` (`src/app/testrun.cpp`), que o bc e o gh podem reaproveitar.)*

- Uma aba com o jogo da cobrinha (no estilo do snake.io) para jogar enquanto compila, movida pelo relógio interno de 60 fps do app (10 dez 2026).
  - *(IA, 10 dez 2026: o jogo e a aba estão no PR da branch `claude/project-thread-kikn1q` (`src/ui/snakegame.*`, `src/ui/snakepage.*`, o item Snake do menu); a cobra anda pelo `Page::animate()` do `FrameClock`, que vem no PR do menu lateral. Falta jogar no celular.)*

- Criar classes como agent controls e agent view para o agente ver e interagir com a interface.

## interface

A filosofia de design deve seguir a mesma do OwlView, mesmo sendo um app que roda no terminal. Ou seja, classes virtuais e hierarquias de classe que definem um modelo padrão, e não cada janela ter o seu próprio código, que deixa a interface inconsistente. Além de facilitar o trabalho para você mesmo: quando criar uma nova aba, for só chamar uma classe que já existe.

Só que primeiro tente montar a interface agora, para depois implementar as funcionalidades, e crie as classes base e virtuais necessárias.

Esta flecha é só para fins de legibilidade e não deve aparecer na interface; no lugar, um botão com o texto escrito em contraste, que pode ser clicável pela touch screen e pelo mouse, ou selecionado pelas teclas mesmo. Inclusive o WASD e o Tab também devem funcionar como teclas no PC, e responder à tecla Tab e ao Control até no Termux, e também ao botão Esc, tanto no PC quanto no Termux: serve para voltar. E o Control+C não pode fechar o app imediatamente: ele tem que mostrar o aviso primeiro, e se tem alguma build rolando, antes; isso está mais detalhado na seção Exit.

Cada flecha representa um botão, e o próximo botão deve estar embaixo, fazendo uma lista:

- \> **Build again || Retry** // Abre uma nova aba com o log. Faz exatamente o último build. Essa opção aparece apenas se tal build aconteceu sem erros, portanto aparece "Build Again"; se ocorreu erro e o código tiver sido mudado, aparece "Retry"; se o código não mudou, a opção não aparece, ou se as configurações de build mudaram também não aparece.

- \> **Build** // exec. Sempre aparece e faz o build normalmente, como foi configurado.

- \> **Build Config** // aba. Abre uma nova com exatamente o que tem no app hoje.

- \> **Custom Build** // modal. Seleciona as flags na hora. Escrevendo com autocomplete e uma lista guia. Ou clicando nas palavras.

- \> **Cleaner** // submenu. Build atual, vcpkg, lixo, tudo.

- \> **Exec** // submenu. Tipo tail, stop, pause, Retry, Append.

- \> **Background** // oculta a UI e deixa o terminal livre. Digitar maestro não cria outra instância: volta para a que foi ocupada. Inclusive, se estiver rolando um build, ele também fica em segundo plano, sem ocupar o terminal.

- \> **Presets** // submenu. Podem ser criados na janela de Build Config.

- \> **Process** // aba. Aparece mostrando se algum processo ou daemon estiver aberto. Com JVM, Gradle, CMake, clang, LLVM, Maven, ninja, Java, Python etc.: todos os processos que a compilação demanda têm que aparecer aqui, e o app tem que rastrear estes processos e ter o handle deles. E, voltando em Exec, lá vai ter uma opção de matar todos os subprocessos e daemons. Isso é muito importante, principalmente porque o Termux pode ter, por exemplo, o vcpkg aberto em um terminal que nem existe mais, ou o Termux fechado mesmo e ainda ter alguma coisa aberta de fundo consumindo a RAM e o processador do celular; então também no Exit todos esses processos que a build criou têm que ser destruídos e liberar a memória. Por isso eu aconselho que haja uma arquitetura de subprocessos invocada pelo maestro, e, se o maestro fechar, todos esses subprocessos também devem fechar junto. Por exemplo, o CreateProcess do Windows. Aliás, vocês têm que lembrar que esse executável tem que ser portado tanto para Linux quanto para Windows, e para o proot também. E funcionar no dnf, apt, apk (do Alpine). Mas o compilador, para o maestro, vai ser o LLVM, até no Windows.

- \> **Adb** // aba. Operações com adb: continuar daqui o projeto PhoneProject arquivado.

- \> **Repo** // submenu. O repositório do projeto contra o GitHub: o que mudou aqui e o que está só lá, commit local (push-local), commit e push (push-cloud), push por cima (--FORCE). O build na nuvem (maestro bc) começa por aqui.

- \> **Gh** // aba. A versão do gh contra a mais nova, a branch do GitHub contra a daqui e as últimas execuções da branch (maestro gh).

- \> **Apk** // aba. Edição de APK: continuar o projeto apkmod em C++, portar o código Python para C++ e continuar o projeto daqui.

- \> **Editor** // aba. Depois. Estilo micro, e barra lateral estilo Kate.

- \> **Files** // aba. Depois, estilo yazi/ranger. Abre o editor.

- \> **Mcp** // uma interface gráfica com todos os MCP, para ativá-los ou não manualmente, e configurações também, e mostrar o log, quem está conectado a tal MCP e qual é o endereço. Lembrando que deve ser feita uma interface para os próprios agentes, sobre administração e uso dos MCP e do próprio app em si.

- \> **Vcpkg** // aba. Depois. Praticamente um vcpkg GUI.

- \> **Options** // aba. Configurações do programa e toggles.

- \> **Help** // aba. Atalhos. Usos. API. Etc. Cada uma abre outra aba.

- \> **About** // modal rolável.

- \> **Exit** // se nada estiver sendo feito, apenas aparece um modal com um OK ou Cancel. Se estiver rolando um build, o OK tem um cooldown de 5 s e o aviso sobre o build que está rolando. Se o OK for confirmado, o executável do maestro e o build são encerrados, e qualquer subprocesso ou daemon também.

Tem que haver uma classe em que todas essas opções possam ser acessadas e configuradas por um agente, e também garantir que o agente possa ver o processo e interagir com o menu, e também conseguir ver o menu em tempo real.

Na aba de Build:

- Depois: um jogo da cobrinha para esperar o build (9 dez 2026).
- E no rodapé da página de Build, um botão para cancelar ou refazer, caso os arquivos tenham sido atualizados.

Talvez no futuro haja uma interface em QML, mas que só chama exatamente esse código aqui. Já que esse código tem um sistema de reflexão e sinais avançados da própria biblioteca, e não precisa de nenhum módulo do Qt para funcionar, inclusive o C++ e o QML para a interface vão ser um subprojeto, e essa interface vai rodar no processo próprio, que só vai chamar esse aqui. Nenhuma biblioteca do Qt deve ser implementada no código desse programa aqui: quando o Qt for usado, vai ser em outra pasta isolada, e não faça nenhuma modificação nesse código aqui para acomodar o Qt; ele é um código próprio, com as bibliotecas próprias, que não incluem o Qt. Não deve haver compilador do Qt nem moc nesse projeto: essas coisas vão para um projeto de interface separado.

E você também está autorizado a buscar bibliotecas no vcpkg que possam facilitar esse código, já que ele é extremamente complexo, principalmente na questão da interface.

\>\>Jr 6 dec 2026;
