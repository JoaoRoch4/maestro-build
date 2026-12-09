AutorTodo

Nota: este documento é feito pelo autor do projeto e não deve ser editado por IA necessariamente quando for pedido aí sim o agente escreve, seja pedido explicitamente, ou para excluir uma tarefa e movê-la para o AutorDone.md. o documento autordone já é escrito por ia para descrever como foi a solução.

Este documento tem prioridade sobre o TODO feito por agentes. Caso houver falta de metas no documento gerado por iá ou inconsistência às metas devem também ser escritos no documento de a e se tiver alguma inconsistência de prioridade ou meta o que está escrito neste documento e apague no da ia. 

## João 

Por ser escrito por um humano esse documento pode conter erros de português ou da transcrição de texto por voz Caso seja encontrado um erro assim pode corrigir. E também é comum eu digitar errado. Não sou uma máquina sou apenas um ser humano. 
Explique a sua tarefa de um modo em que eu possa entender porque muitas vezes o agente trabalha em um framework que eu não entendo, ou ainda estou aprendendo comendo o caso do qt e Qml então uma explicação é sempre boa no sentido de ensinar. Também deixe comentários no código explicando o que esse código faz e como.
Também tenho pouco conhecimento em TS e JS por isso num código nessas línguas eu vou precisar de mais explicação já Python Eu conheço bastante então a explicação pode ser mais complexa. E c++ dispensa comentários né. Mesmo assim explique, principalmente se o caso for vulkan, Open GL, libplacebo que aí eu vou precisar realmente de muita explicação. Também de muita explicação sobre programação de GPU em geral que é uma coisa que eu quase não sei nada principalmente Vulcan ou programação de vídeo que eu acho uma coisa extremamente complexa principalmente o que usa ffmpeg MPV e libplacebo. Áudio também sei muito pouca coisa. bibliotecas de terceiro como reflete CPP e MPV, stb imgui . Mídia em geral é um campo completamente novo para mim ainda.
E se puder também sem um pouco dos comandos do Linux.
Toda vez que um agente cria uma lista de tasks em que eu sugerir a tarefa em si a tarefa deve ser imediatamente anotada neste documento. Quando eu decidir terminar a sessão o que ficou para trás que eu pedi muitas vezes é perdido então anotem aqui se possível.

Bom trabalho.

## agora

!!!! O maestro ainda não consegue fazer builds na nuvem, nem download, nem log detalhado.
(IA, 6 dez 2026: o começo deste item, "Consertar a merda que agente fez com termux docker. Rodar a nuvem no ubuntu com cache e fazer um .elf", está feito e foi para o AutorDone.md. Falta o que está acima: é o `maestro bc` e o `maestro gh`, mais abaixo.)

Fazer o código do maestro compilar para um .so, e o maestro compilar a si mesmo e só fechar para linkar depois de linkar um exe que prova que funciona (6 dez 2026)

O maestro como host do Doxygen (9 dez 2026: "ligue o server do doxygen do owlview e abra no ff", "faz o maestro doxy open firefox", "e o maestro vira o host", "ai também maestro doxy close", "depois faz o maestro chamar o doxygen automaticamente no build doc"): `maestro doxy open` serve o HTML do Doxygen do projeto e abre no Firefox, `maestro doxy close` desliga, e o build com `-d` abre sozinho no fim.

A linha branca piscando durante o build (9 dez 2026: "o que tá me incomodando agora essa linha branca piscando")

Ajustar as cores no Windows, para o futuro (9 dez 2026): se a pessoa não estiver usando o PowerShell ou o Terminal do Windows, o build sai todo sem cor, só no padrão; e fazer os ajustes chamando as funções do windows.h e do WinRT quando estivermos num ambiente Windows. (IA, 9 dez 2026: no Windows o termcolor usa por padrão o modo antigo do console, que só conhece as 16 cores com nome, e nele as cores RGB (`color<r,g,b>`, `on_color<r,g,b>`) não escrevem nada, sem erro; o fundo pelo tempo da linha nova depende delas. O caminho: no começo, `GetConsoleMode` e `SetConsoleMode` com `ENABLE_VIRTUAL_TERMINAL_PROCESSING` (do windows.h) ligam os códigos ANSI no console do Windows 10 em diante, e o termcolor compila com `TERMCOLOR_USE_ANSI_ESCAPE_SEQUENCES`; se o console recusar, a tela usa a `PlainLook`, sem cor. O WinRT não tem API de console; o que ele pode trazer, a ver no porte.)


Fazer o build do maestro no proot Fedora (6 dez 2026) (IA, 6 dez 2026: o preset `fedora` existe desde o `87bce18`. Ele compilou pela primeira vez na nuvem nova, no Ubuntu, e o `.elf` de lá roda no proot; no próprio proot ainda não compilou: não há `build-fedora/maestro`)
Escrever o `maestro gh` e o `maestro bc` (buildcloud), que o usage lista mas nunca existiram; o gh vai ter UI (6 dez 2026) (IA, 6 dez 2026: nenhum dos dois existe ainda. O usage lista o `maestro bc` (`src/app/options.cpp`), mas a linha de comando não tem a palavra; o `maestro gh` nem aparece no usage. O que já fala com o GitHub: o `-g` (`src/steps/cloudstep.cpp`: acha ou dispara a execução, acompanha e baixa o artifact) e o `maestro test` (`src/app/testrun.cpp`), que o bc e o gh podem reaproveitar.)

Criar classes como agent controls e agent view para o agente visual e interagir com a interface 
Criar uma janela interna como log dentro e abas
Menu principal
Tudo que esta agora vai para dentro de um menu Build Config
Criar um sistema de janelas e abas com classes virtuais puras e hierarquias. 
As janelas ocupam o terminal como editores de texto no terminal. E tem que se adaptar a rotação do celular! Inclusive a versão horizontal tambem vai ser a janela na versão de pc.
Sistema de janelas e abas estilo emacs


## interface

A filosofia de design deve seguir a mesma do OlwView mesmo sendo um app que roda no terminal. Ou seja classes virtuais e hierarquias de classe que definem um modelo padrão e não cada janela ter o seu próprio código que deixa a interface em inconsistente. Além de facilitar o trabalho para você mesmo quando criar uma nova aba for só chamar uma classe que já existe.

Só que primeiro em tentar montar a interface agora para depois implementar as funcionalidades e crie as classes base e virtuais necessários; 

esta flecha é só para fins de legibilidade ou não deve aparecer na interface e sim no lugar um botão com o texto escrito em contraste que pode ser que o icável e o touch screen mouse ou selecionado pelas teclas mesmo inclusive o wasd e tab também deve funcionar como teclas no pc e responder a tecla tab e Control até do termux e também o botão esc tanto no PC quanto no termux. serve para voltar e o control c não pode fechar o app imediatamente ele tem que mostrar o aviso primeiro e se tem alguma build rolando antes isso tá mais detalhado na sessão exit.

Cada flecha representa um botão e o próximo botão deve estar embaixo fazendo uma lista

>Build again || Retry // Abre uma nova aba com o log. faz exatamente o último build. Essa opção aparece apenas se tal build aconteceu sem erros, portanto aparece "Build Again"; Se ocorreu erro e o código estiver sido mudado aparece "Retry" se o código não mudou a opção não aparece ou as configurações de build mudaram também não aparece;

>Build // exec. sempre aparece e faz o build normalmente como foi configurado

>Build Config // aba. Abre uma nova com exatamente o que tem no app hoje.

>Custom Build // modal. seleciona as flags na hora. Escrevendo com autocomplete e uma lista guia. Ou clicando nas palavras.

>Cleaner // submenu. buiild atual, vcpkg, lixo, tudo.

>Exec // submenu. tipo tail stop pause Retry Apend.

>Background // oculta a ui e deixa o terminal livre. digitar maestro não cria outra instância. Volta pra a que foi ocupada. Inclusive se estiver rolando um build ele também fica em segundo plano sem ocupar o termina.

>Presets // submenu. podem ser criados na janela de Build Config

>Process // aba. aparece mostrando se caso algum processo ou daemon estiver aberto. Com jvm, gradle, cmake, clang, llvm, maven, ninja, java, python, etc.. todos os processos que a compilação demanda tem que aparecer aqui e o app tem que traquear estes processos e ter o handle deles. E voltando em >Exec lá vai ter uma opção de matar todos os subprocessos e daemons. Isso é muito importante principalmente porque o termux pode ter por exemplo o vcpkg aberto em um terminal que nem existe mais ou o termux fechado mesmo e ainda tem alguma coisa aberta de fundo consumindo a RAM do celular e processador então também no >exit todos esses processos que a build criou tem que ser destruídos e liberar da memória. Por isso eu aconselho que haja uma arquitetura de subprocessos invocada pelo maestro e se o maestro fechar todos esses subprocesso também devem fechar junto. Por exemplo o createProcess do windows. Aliás vocês tem que lembrar que esse executável tem que ser portado para tanto Linux quanto Windows e o proot também. E funcionar no dnf, apt, apk(do Alpine). Mas compilador, para o maestro, vai ser o llvm até no windows.

>Adb // aba. Operações com adb continuar daqui o projeto phone project arquivado.

>Repo // submenu. O repositório do projeto contra o GitHub: o que mudou aqui e o que está só lá, commit local (push-local), commit e push (push-cloud), push por cima (--FORCE). O build na nuvem (maestro bc) começa por aqui.

>Gh // aba. A versão do gh contra a mais nova, a branch do GitHub contra a daqui e as últimas execuções da branch (maestro gh).

> Apk  // aba. Edição de apk continuar o projeto APK mod em CPP cortar o código Python para CPP e continuar o projeto daqui
>Editor//aba. depois. Estilo micro e barra lateral estilo kate

>Files//aba. depois estilo yazi/ranger. Abre o editor

>Mcp // uma interface gráfica com todos os MCP para ativar os ou não manualmente e configurações também e mostraram o log qual a gente está conectado a tal mcp e qual é o endereço. Lembrando que deve ser feita uma interface para os próprios agentes sobre administração e uso dos mcp e do próprio app em si.

> Vcpkg// aba// depois.  praticamente um vcpkg gui.

>Options//aba. configurações do programa e togless

>Help //aba. Atalhos. Usos. Api. Etc. Cada uma abre outra aba.

>About //modal scrolavel.

>Exit // se nada estiver sendo feito apenas aparece um modal com um ok ou cancel. Se estiver rolando um Build o ok tem um cooldawl de 5s e o aviso sobre o a bild que está rolando. Se o ok for confirmado o executável do maestro e a build são encerrados e qualquer subprocesso ou daemon tambem.

Tem que haver uma classe em que todas essas opções podem ser acessados e configuradas por um agente e também garantir que o agente possa haver o processo e interagir com o menu e também conseguir ver o menu em tempo real.

Na aba de Build eu quero que seja possível que o programa não roube o scroll como acontece agora. 
(9 dez 2026: "não dá para escrolar durante a Build"; "no plano da nova UI a build é a rolar dentro de uma janela do app com botões em cima para parar, para pausar e tal"; "aí podia ter um botão que tranca o scroll"; "trancar significa que volta o auto scroll e destrancar eu posso rolar para onde eu quiser"; "aquele log de build não vira o terminal inteiro, deve vir uma janelinha que se eu quiser ir para outro lugar eu posso"; "o que é mais essencial que eu quero é que o build não trave o terminal inteiro, consuma o terminal inteiro")
Depois: um jogo da cobrinha para esperar o build; e um atalho que só põe o app em segundo plano, e o build continua (9 dez 2026)
E não roda a pé da página de Build um botão para cancelar ou refazer caso os arquivos tenham atualizado.

Talvez no futuro aja uma interface em qml mas que só chama exatamente esse código aqui. Já que esse código tem um sistema de reflexão e sinais avançados da própria biblioteca e não precisa de nenhum módulo do que ter para funcionar inclusive o cpp e qlm para interface vão ser um subprojeto e essa interface vai rodar no processo próprio que só vai chamar esse aqui. Nenhuma biblioteca do qt deve ser implementada no código desse programa aqui quando que te for usado vai ser em outra pasta isolada e não faça nenhuma modificação nesse código aqui para acomodar o qt ele é um código próprio com as bibliotecas próprias que não incluem o qt. Não deve haver compilador do que tem moc nesse projeto essas coisas vão para um projeto de interface separado. 

E você também está autorizado a buscar bibliotecas no vcpkg que possam facilitar esse código já que ele é extremamente complexo principalmente na questão da interface.

>>Jr 6 dec 2026;


