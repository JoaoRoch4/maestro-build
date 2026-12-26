AutorDone

As tarefas do `AutorTodo.md` que foram concluídas, e os pedidos do autor numa sessão que já saíram prontos. A IA escreve cada uma contando a solução, do jeito que o autor pediu no `AutorTodo.md`: explicando o que foi feito, para ensinar. O mais novo em cima. O que os agentes fizeram por conta própria fica no `done.md`.

## 26 dez 2026

### O build.py compila no GitHub

Pedido: "Adiciona a comp no gh no .py do maestro".

`./build.py --cloud` faz o GitHub compilar e testar o maestro, e a sua máquina só baixa e instala o resultado. No celular, do Termux: `python3 build.py --cloud`. Ela não precisa de compilador nem do vcpkg, só do `gh` logado.

Como funciona:

1. Pergunta ao GitHub em que commit está o branch deste checkout. A nuvem só conhece o que recebeu push, então o script avisa se o que está aqui é diferente.
2. Procura uma execução daquele commit que já deu certo, ou que ainda está rodando. Só dispara outra se não houver nenhuma: assim, repetir o comando não compila de novo, e um comando interrompido continua de onde estava.
3. Mostra cada etapa quando ela começa. Se a nuvem falhar, diz qual etapa falhou e o comando que mostra o log.
4. Baixa o executável do seu sistema e roda `maestro help` com ele. Só instala se ele abrir, e o de antes fica ao lado como `maestro.old`.

A troca é por mudança de nome, não por cópia em cima: o Linux recusa escrever num executável que está rodando ("Text file busy"), mas deixa mudar o nome dele.

## 22 dez 2026

### O Build do menu só volta para a janela do build

Pedido: "conserta o bug do maestro, que quando você clica na aba Build, era só para ela retornar para a janela de Build. […] ela é só para voltar para a janela de build, acabou."

O que acontecia: com o build rodando, o Build do menu mostrava um aviso; depois que o build acabava, ele fechava a janela e começava outro build. Se esse outro não pudesse começar, o maestro saía com o erro.

Agora, se existe a aba do build (rodando, pausado ou já terminado), o Build só mostra essa aba. Se o build roda fora desta janela (você o deixou em segundo plano, ou outro terminal o começou), o Build abre a janela dele; é o mesmo que o comando novo `maestro window`. Só quando não existe build nenhum, ou depois de fechar a aba do que terminou no ❌, ele começa um.

Para compilar de novo sem fechar a aba, o primeiro item do menu aparece quando o build termina: **Build again** se deu certo, **Retry** se falhou.

### O Background do menu

Pedido: "Faz a aba background, colocar o maestro em background também". Era o item da lista: "oculta a UI e deixa o terminal livre. Digitar maestro não cria outra instância: volta para a que foi ocupada. Inclusive, se estiver rolando um build, ele também fica em segundo plano, sem ocupar o terminal."

O item faz o mesmo que o botão Background da janela: a interface some, o terminal fica livre e o build continua. Digitar `maestro` abre de novo a janela desse build, do começo do log. O build já era um processo à parte, então não há nada para "congelar": a interface pode sair, e a próxima acha o build pelo arquivo `.pid` dele.

Falta uma parte: reabrir a janela só vale para o build de um APK. O de uma biblioteca, o de um projeto TypeScript e o `maestro self` também continuam em segundo plano, mas o `maestro` seguinte abre o menu; o log de cada um diz como foi.

Sem build nenhum, o Background fecha a interface, e o próximo `maestro` abre o menu do começo: as abas que estavam abertas não voltam.

### A aba Projects só escolhe o projeto

Pedido: "aquela aba projetos tá toda bugada também. Ela fala que quando você clica, ela fala que começou a build, sendo que você não vê a build em lugar nenhum. […] E nem é para começar a build, é só para selecionar o projeto mesmo."

O que acontecia: um toque na owl-stl ou no Upper-Level-Vulkan as compilava em segundo plano, sem janela, em vez de escolhê-las, e só abrir a aba já compilava as defasadas. E, depois de trocar de projeto, o Build ainda usava as opções do projeto anterior: um `-x` do OwlView era recusado no ImageBoardHelper, e o maestro saía.

Agora um toque só escolhe: o ✓ muda para ele, e o menu passa a usar as opções salvas desse projeto. Nada compila sozinho. Com a owl-stl ou o vkl escolhido, o **Build** compila a biblioteca na janela do build, com Stop, Pause e o log. O toque no próprio maestro abre a aba Self, que é onde ele se compila.

### Liberar memória, dentro do maestro

Pedido: "O freememory.py que eu tinha no Termux sumiu. […] já faz aquela lógica de liberar memória em C++ mesmo dentro do maestro."

O `-M` não chama mais o `FreeMemory.py`. O próprio maestro fala com o Android pelo adb (ou pelo Shizuku) e segue as mesmas regras do script:

- **Fecha** (`am force-stop`) os seus apps que estão rodando, o Chrome, o YouTube e o YouTube Music.
- **Encerra só em segundo plano** (`am kill`) os outros, inclusive os do sistema. O e-mail entra aqui e nunca é fechado de vez, porque um app fechado assim não recebe mais notificação até você abri-lo.
- **Nunca toca** no Termux, no Shizuku, no Claude, na VPN, nas senhas, nos mensageiros, na tela inicial, no teclado, no que está tocando som, no núcleo do sistema e no app do projeto.

Para liberar a memória sem compilar: `maestro step free-memory`. Com `--browsers-on`, os navegadores e o YouTube ficam.

### A owl-stl e o vkl na aba Projects

Pedido: "Faz maestro compilar o owlstl e vkl na aba projetos e automaticamente se tiver defasado". Perguntado quando, a escolha foi "Ao abrir a aba Projects".

(No mesmo dia a aba deixou de compilar: agora ela só escolhe o projeto, e o Build é que compila; veja acima.)

A aba mostra as duas com o estado: em dia, defasada, compilando ou não terminou. No terminal é `maestro libs` (as defasadas) ou `maestro libs owl-stl` (essa, sempre).

"Defasada" quer dizer que algum arquivo de código mudou depois do último build que deu certo. O maestro compara as datas dos arquivos, então vê até uma edição sem commit. Uma que falhou, ou que você parou, só volta sozinha quando o código mudar. O log fica em `libs/maestro-build.log`.

### Os botões Copy log e Copy error na janela do build

Pedidos: "Vai no maestro e cria um botao copiar arquivo de log", "E coloca o arquivo na clipboard" e "E ja poe copiar bloco de erro do começo do erro ao fim".

A janela do build (e a do `maestro self`) tem agora o botão **Copy log**, durante o build e depois dele. Ele copia o arquivo do log inteiro para a pasta Download do celular (`~/Downloads` num PC), com o mesmo nome, e uma linha embaixo dos botões diz onde ficou, ou por que não deu. Dali qualquer app o anexa.

O texto do log também vai para a área de transferência, pronto para colar, pelo `termux-clipboard-set` do Termux:API. O Android passa a cópia de um app para o outro num pacote de no máximo 1 MB, com 2 bytes por letra; por isso um log de mais de 300 KB vai só com o final, e a linha avisa. O arquivo no Download é sempre inteiro.

O **Copy error** aparece quando o build termina com erro. Ele copia só do primeiro erro até o fim do log, também para o Download (`<log>-error.log`) e para a área de transferência. O começo é a linha em que a ferramenta anuncia o erro: o `FAILED:` do ninja (com o arquivo e o comando), o `error:` do clang, do lld e do vcpkg, o `CMake Error`, o `FAILURE:` do Gradle e o `e:` do Kotlin.

Quem copia é a thread que já lê o log, não a da tela, porque a memória compartilhada do Android pode demorar. O pedido fica numa variável separada da do Stop e do Pause: um toque no Copy log logo depois do Stop não apaga o Stop.

### O maestro compila o TypeScript do ImageBoardHelper, e a aba Projects

Pedido: "Faz o maestro compilar o ts do ibh e cria um menu de projetos ativos". Nas perguntas, você escolheu a aba Projects e "build, check e deploy".

**Dois tipos de projeto.** Até aqui o maestro só aceitava uma pasta com `CMakePresets.json` e `.git`, o OwlView. Agora uma pasta com `.git` e um `package.json` que tem o script `build` também é um projeto: o ImageBoardHelper. O `package.json` é o arquivo do Node que diz o nome do pacote e os comandos dele: `npm run build` roda o que está escrito em `"build"`. Uma pasta com `package.json` mas sem `.git` (o `src/ts` do OwlView) continua sendo só uma parte do projeto de cima.

**O Build num projeto TypeScript** roda três comandos do próprio script, nessa ordem:
- `npm run build`: gera o `image-board-helper.user.js` a partir do `src/` (tira os tipos do TypeScript e junta os módulos num arquivo só).
- `npm run check`: confere que o arquivo gerado é o que está commitado, os tipos (o compilador do TypeScript), o ESLint, as traduções e os testes das ferramentas.
- `npm run deploy`: instala no Firefox do celular pelo link do commit no GitHub, como o deploy do MCP `phone`. Ele recusa um commit que ainda não foi enviado.

Um passo só roda se o anterior passou: um achado do check não deixa nada ir para o celular. As letras do APK (`-x`, `-D`…) são recusadas, dizendo quais; valem `-B` (segundo plano) e `-L` (o log). O log fica em `logs/npm-<data>.log` do script, e num terminal o build aparece na janela de build, com Stop e Background, como o `maestro self`.

**Onde o npm roda.** Do mesmo lado onde o maestro roda, nunca pelo `native`. O motivo é o `node_modules`: ele tem o compilador nativo do TypeScript 7, que é um binário de uma plataforma só (glibc no proot, Bionic no Termux). Ele serve só do lado que rodou o `npm ci`.

**A aba Projects** lista os projetos da pasta do atual (o `~/projects`). Cada um aparece com o tipo (APK, TypeScript ou o próprio maestro), o atual com ✓ e um build de APK em andamento marcado. Um toque troca o projeto, como `maestro change proj -C`, e o Build do menu passa a compilar o escolhido. O maestro aparece, mas se compila pela aba Self.

**Conferido aqui na nuvem:** os testes novos (tipos de projeto, a lista, o build npm com o runner falso, a regra das letras, a aba) e a suíte inteira (349 testes, com o passeio por toda a interface). Também o `maestro B` de verdade no ImageBoardHelper: o build e o check passaram, e o deploy recusou porque o commit ainda não estava no GitHub. **Falta no celular:** o `npm ci` do script do lado onde o maestro roda, o deploy de verdade e o build pelo preset `termux` (a libc++ do celular).

## 9 dez 2026

### A janela do build: o log numa aba, com Stop, Pause, Lock e Background

Pedidos: "o que tá me incomodando agora essa linha branca piscando e também o fato que não dá para escrolar durante a Build"; "no plano da nova UI a build é a rolar dentro de uma janela do app com botões em cima para parar, para pausar e tal"; "aí podia ter um botão que tranca o scroll"; "trancar significa que volta o auto scroll e destrancar eu posso rolar para onde eu quiser"; "o pausar podia ser ele guarda o que já foi compilado e depois volta usando o cache que já foi criado"; "o que é mais essencial que eu quero é que o build não trave o terminal inteiro", "tipo o nvtop", "e o emacs mesmo"; "você já podia criar uma hierarquia de classes melhor para desenhar janelas igual tá lá no ui skeleton", "tem que ser atualizado principalmente com o novo sistema de cor"; "e use truecolor de 24 bits rgb". E, do `AutorTodo.md`: a janela interna com o log e abas, o menu principal, o Build Config, o sistema de janelas e abas com classes virtuais, estilo Emacs, que se adapta à rotação; e o atalho que põe o app em segundo plano enquanto o build continua.

**Por que a linha piscava e o scroll fugia.** A tela antiga escrevia direto no terminal: a cada 200 ms ela apagava a última mensagem e o rodapé (`\x1b[J`, "apaga até o fim da tela") e os escrevia de novo. O Termux às vezes desenhava a tela entre o apagar e o escrever, e o rodapé branco piscava. E todo terminal pula para o fim quando chega texto novo, então não dava para rolar. A solução não foi remendar isso, foi parar de escrever no rolamento do terminal: agora o maestro desenha a tela inteira dele, como o nvtop e o Emacs, com o **FTXUI**, a biblioteca de interface de terminal que o menu já usava. O FTXUI monta o quadro todo na memória e manda só o que mudou, de uma vez, por isso nada pisca. O rolamento é do próprio maestro, que guarda as linhas e mostra a fatia que você escolheu.

**As janelas.** O esqueleto que estava parado numa worktree desde 6 dez veio para o código e passou a compilar (ele nunca tinha compilado):
- O `Shell` é o gerenciador: uma janela de menu, uma janela de abas e modais por cima, como o Emacs. As teclas: setas, WASD, Tab, Esc para voltar, `C-x o` para trocar de janela, `C-x k` para fechar a aba, e o Ctrl+C abre o modal do Exit em vez de matar o programa.
- Toda tela é uma `Page`, uma classe com funções virtuais (`make()`, `title()`, `controls()`, `closable()`). Listas são `ListPage` e diálogos são `Modal`. Uma aba nova só diz o que tem; o desenho e as teclas vêm das classes-base, como você pediu na filosofia do OwlView.
- A `ScreenLayout` escolhe a disposição pelo formato do terminal: em pé, o menu vira uma aba; deitado (ou no PC), o menu fica ao lado das abas.
- O `MainMenu` tem todos os itens da sua lista, na ordem. Os que ainda não existem abrem uma página que diz o que vão ser.

**As cores, numa hierarquia.** As cores da linha do log viraram dado, uma vez só: a `Palette` (`src/ui/palette.h`) tem os RGB de cada parte da linha, do fundo pelo tempo e da interface (moldura, botões, rodapé). Duas classes leem dela: a `TermLook` pinta o texto no terminal (o termcolor), e a `ScreenLook` pinta a mesma linha no FTXUI, com `Color::RGB`, ou seja, truecolor de 24 bits. Por isso a linha tem as mesmas cores na tela antiga e na janela nova, e mudar uma cor é mudar um número num lugar só.

**A aba do build (`BuildPage`).**
- **Em cima, os botões:** Stop, Pause (que vira Resume), Lock e Background (que vira Close quando o build acaba). Um agente aperta pelo id, o mesmo que você toca.
- **No meio, o log**, com as mensagens numeradas, o spinner, as horas e as cores pelo tempo.
- **Embaixo, o rodapé**, com a fase, o progresso e o cronômetro; no fim, o resumo de cada fase.
- **Lock:** trancado, o log segue o fim. Destrancado, fica onde você deixou, e as setas, PageUp/PageDown, Home/End e a roda (o deslizar do dedo no Termux) o movem. Rolar para cima destranca sozinho, e End ou o Lock trancam de novo.

**O build em outro processo.** Você sugeriu "jogar toda essa parte de build em si para outro processo e o processo atual só [cuida da] interface e captura o log". Isso já era assim: o build é o `maestro step worker`, que roda no Termux pelo `native` e escreve o log, e a tela só lê o log. O que mudou foi como a tela lê:
- Uma thread à parte (`std::jthread`) lê o arquivo a cada 200 ms e põe o que achou numa "caixa de entrada" protegida por um mutex.
- Só a thread da tela esvazia a caixa e mexe na aba, então as duas nunca mexem na mesma coisa ao mesmo tempo.
- Parar um build espera o arquivo `.pid` do worker por até 10 s. Isso acontece na thread de leitura, então a tela nunca trava esperando.

**Pause e Resume.**
- O **Pause** para o worker do mesmo jeito que o Stop (o boost é desfeito), mas a aba fica em "pausado".
- O **Resume** roda o mesmo build de novo, no mesmo log. Tudo o que já foi compilado fica onde estava: os `.o` que o ninja já tem, o ccache e as bibliotecas do vcpkg. Por isso ele continua de onde parou, e as horas seguem contando do começo do build.
- O Resume tira o `-c` (que apagaria a pasta de build) e o `-M` (que fecharia seus apps de novo).
- Ele espera o worker pausado terminar, porque o fim do velho apagaria o `.pid` do novo.

**Background.** O botão Background devolve o terminal e o build continua; o `maestro tail` volta a acompanhar. É o atalho do item da lista, por enquanto como botão, sem tecla.

**Quando aparece.** Só num terminal de verdade. Pelo `native` (os agentes), num pipe ou com `-B`, o maestro escreve as linhas como antes. Enquanto o build roda, os itens do menu que começariam outra coisa mostram um aviso. Depois que ele acaba, o que você escolher no menu (Build de novo, Tail…) roda em seguida.

**Prova:** a nuvem (`maestro.yml`, Linux) verde no `4e5dcbc` e no `d10f12b`, com os testes novos (`test_buildpage`, `test_screenlook`, `test_mainmenu`). O build nativo no celular desta parte ainda vai ser rodado por você; o anterior, com o esqueleto, a `Palette` e a `BuildPage`, compilou no celular, e os dois testes que falharam lá eram expectativas erradas, já corrigidas.

### O maestro como host do Doxygen: `maestro doxy`

Pedidos: "ligue o server do doxygen do owlview e abra no ff", "faz o maestro doxy open firefox", "e o maestro vira o host", "ai também maestro doxy close", "depois faz o maestro chamar o doxygen automaticamente no build doc"; e o item Docs no menu, que o agente do Doxygen e a sessão da interface combinaram. O outro agente fez o desenho e parou antes do código quando o Termux travou; esta sessão escreveu tudo seguindo o desenho dele.

**O que faz.**
- `maestro doxy` (ou `maestro doxy open`) acha o `build/<pasta>/doc/html` mais novo do projeto, o que o `-d` gera com o Doxygen. Ele o serve em `http://127.0.0.1:8750/index.html` e abre o Firefox nesse endereço.
- `maestro doxy close` desliga o servidor.
- Um `maestro B -d` que deu certo abre a documentação sozinho no fim, depois de desfazer o boost, porque o boost congela o Firefox.

**O maestro é o servidor.**
- Não há Python nem script: o servidor é o da **cpp-httplib**, a mesma biblioteca do relógio da internet, já linkada.
- O `open` inicia `maestro doxy host <pasta>` num processo de sessão própria (`setsid`), que continua vivo depois que o maestro que o abriu termina.
- O número do processo (o pid) vai para `logs/doxy-host.pid`. Antes de mandar o sinal para parar, o `close` confere em `/proc/<pid>/cmdline` que aquele pid ainda é um servidor do maestro. Um pid velho pode ter virado outro programa, e ele nunca mata um programa errado.
- Se a porta 8750 já estiver ocupada, ele avisa em vez de subir outro servidor.

**Um detalhe de sinais.** Para parar, o servidor recebe um SIGTERM. A forma comum de tratar sinal é um *handler*, uma função que o sistema chama no meio de qualquer coisa. Dentro dela só se pode chamar um punhado de funções "seguras para sinal", e o `Server::stop()` da cpp-httplib não é uma delas. Então o servidor bloqueia o SIGTERM em todas as threads, e uma thread dele espera o sinal com `sigtimedwait` (que "recebe" o sinal como se fosse uma mensagem) e aí chama o `stop()` normalmente.

**O item Docs.** No menu da janela do build, o Docs sobe o servidor e abre o Firefox, mostra "Docs (running)" enquanto o servidor está no ar, e o para no segundo toque. O menu não conhece o servidor: ele só vê uma interface, o `DocsControl`, e o programa entrega a de verdade. Os testes entregam uma falsa.

**Prova:** a nuvem verde no `d10f12b`, com os testes do parser e do `DoxyHost` contra um `Runner` falso (nenhum processo de verdade é iniciado ou sinalizado nos testes). O build nativo vai ser rodado por você.

### A hora pela internet, a data no log, e a linha mais legível

Pedidos, na mesma sessão: "ajusta o relogio online ja que o proot e termux erram", "online nao depende de plataforma pra pegar o horario", "baixa uma biblioteca de web no vcpkg para o proprio app acessar a hora", "daai nao depende de gh instalado", "colaca uns fallback tipo time.microsoft.com e outros"; "a data em padrao internacional tambem d/m/a h/m/s" e depois "bota 24h entao"; "o fundo verde é quando passa de 1m antes é fundo do terminal senao fica tudo verde", "neon de vomito", "e bota um verde mais suave"; "e da um tab na quebra de linha sucessivamente"; "adiciona um conometro dentro da linha indivigualmente"; "deixa cada topico da linha com uma cor nao tudo branco senao cansa olhar"; "cria um classe template para desenhar a linha com todoas esas mudanças", "e que aceita true color rgb tambem".

**O relógio da internet.** Primeiro eu medi: às 15:40 o relógio do sistema (que é um só para o Android, o Termux e o proot; o que muda entre eles é só o fuso, e os três estavam em -04) batia no segundo com a internet. Mesmo assim, agora o maestro busca a hora ele mesmo, com a **cpp-httplib**, uma biblioteca de HTTP que já estava no `vcpkg.json` desde 5 dez e não era usada; não foi preciso baixar nada. Ele pede a página inicial de um site por HTTPS (`HEAD /`) e lê o cabeçalho `Date` da resposta, que todo servidor web manda com a hora em UTC. Sem `gh`, sem `curl`, igual em todo sistema. Você tinha escolhido o GitHub, mas medindo eu vi que o `Date` do api.github.com vem **velho**, até 14 s (ele responde de um cache), enquanto Microsoft, Google e Cloudflare batiam entre si e com o sistema em menos de 1 s. Então o maestro pergunta aos três e usa a **mediana**: se um errar, os outros dois vencem. O `time.windows.com` da Microsoft e o `time.cloudflare.com` só falam NTP, um protocolo de hora por UDP que não é web, e a cpp-httplib não fala NTP. Detalhes:
- **HTTPS e certificados:** para confiar no site, o OpenSSL precisa do arquivo com os certificados das autoridades (o "CA bundle"). O OpenSSL que o vcpkg compila procura esse arquivo na pasta de build do vcpkg, que não existe quando o maestro roda. Então o maestro procura o do sistema: o `$SSL_CERT_FILE`, o do Termux (`$PREFIX/etc/tls/cert.pem`), o do Fedora, o do Debian/Ubuntu, o do Alpine. A verificação nunca é desligada.
- **A conta:** o maestro lê o relógio antes e depois do pedido, e a diferença é a hora do site menos o meio desses dois instantes. Até 2 s conta como zero, porque o `Date` só tem segundos inteiros e o pedido leva um.
- **Onde ela vale:** só na hora mostrada (o `RunLog::clock()` soma a diferença). O nome do log e o tempo do build (`0:42`) continuam no relógio do sistema, porque o front (no proot) e o worker (no Termux) calculam o começo do build cada um por conta, e os dois precisam bater.
- **Sem atrasar o build:** o worker pergunta numa thread à parte (`std::jthread`), enquanto roda os primeiros passos; a resposta leva uns 2 s. A última linha do log diz o que ele achou: `Done in … ; clock +0s from www.microsoft.com, www.google.com, www.cloudflare.com`.
- **`maestro clock`:** uma palavra nova que mostra a hora do sistema, a do maestro e o arquivo de certificados. Rodado no Termux às 16:40: `+0s` dos três sites, em 2,3 s.

**A data no log.** Todo carimbo do arquivo de log agora começa com a data: `09/12/2026 16:40:06   0:42  texto`, em 24 h. A leitura dos carimbos (`LineColor::split`) entende o formato novo e o antigo, `16:40:06   0:42`, então os logs de antes continuam legíveis. Na tela, a data aparece uma vez: na primeira mensagem, quando o dia muda e no fim de uma mensagem que passou da meia-noite.

**A linha mais legível.**
- **Fundo só de 1 min em diante.** Abaixo disso, o fundo do terminal; o verde de antes era o de quase toda linha. Os tons ficaram mais escuros: um verde suave `rgb(58,102,72)`, âmbar em 3 min, vinho em 5 min, vermelho 255 em 15 min.
- **Cada parte numa cor.** Sem fundo: número magenta, fase ciano, texto na cor do tipo (erro vermelho, aviso amarelo), horas azul claro, duração amarela, tempo do build verde, spinner ciano. Sobre um fundo, as mesmas partes em cores claras (fundo escuro) ou escuras (âmbar).
- **Recuo.** Quando uma mensagem quebra, as linhas seguintes começam com 4 espaços. Um tab de verdade no terminal anda 8 colunas, quase 1/8 da tela do celular; se quiser 8, é a constante `LineLayout::kIndent`. Para isso o maestro passou a quebrar a linha ele mesmo, em vez de deixar o terminal quebrar. Assim ele sabe exatamente quantas linhas cada mensagem ocupa (o que o redesenho precisa), e sumiu a célula verde solta que aparecia no seu print.
- **Cronômetro na linha.** A mensagem aberta mostra o próprio tempo depois do spinner: `⠙ +2:13`.

**A classe template.** O desenho da linha saiu da `BuildView` para `src/ui/messageline.h`:
- `MessageLine<Look>` recebe os pedaços da linha (número, fase, texto, horas…), quebra e pinta.
- O parâmetro `Look` é uma "política": uma classe com duas funções estáticas, `put()` (escreve as cores de um pedaço antes do texto) e `end()` (desliga as cores depois). Um *concept* do C++20, `LineLook`, diz ao compilador o que uma política precisa ter; uma classe sem `put()` nem compila como `Look`.
- Duas políticas: `TermLook` (as cores do termcolor) e `PlainLook` (sem cor: fora de um terminal e nos testes). As janelas que vêm depois podem trazer a sua.
- **RGB:** as cores de 24 bits do termcolor são templates (`termcolor::color<58, 102, 72>`): a cor faz parte do nome da função, então precisa ser conhecida na compilação. Para elas caberem numa tabela `constexpr` ao lado das cores com nome, há `kInk<r, g, b>` (texto) e `kPaper<r, g, b>` (fundo), *variable templates* que viram o ponteiro da função do termcolor. Uma linha da tabela pode ter `&termcolor::magenta<char>` (segue o tema do terminal) e `kInk<215, 215, 215>` (cor exata) lado a lado.
- A `BuildView` ficou só com o estado (a mensagem aberta, o histórico, o chão).

**Prova:** o `native maestro self test` no celular, 224 testes passando (5 de `[messageline]`, 5 de `[onlineclock]`), e o `native maestro clock` acima. O aviso que aparece no build (`test_project.cpp:155`, `missing field 'adb'`) é antigo.

### A linha nova do log do build, e a tela que se refaz com a pinça

Pedidos (do `AutorTodo.md`): trocar a linha `1871: vcpkg: -- Building arm64-android36-dbg` por "(Mensagem numero sem confindir com quebra de linha) Contexto: mesagem. hora de inicio (animação similar a do npm. até terminar. Não quebre a linha ainda! Depois: ) hora do termino. Duração da linha. Duração atual de build. Ponto e vigula. Quebra a linha. De cor de fundo verde ameralo de até vinho escuro +5m dependo do tempo +15m vermelho 255"; e, na sessão, "recalcular o tamanho com a pinça no terminal quando afastar ele refaz as linhas", "mesma coisa com ctrl scowl up". As três escolhas que você fez na pergunta: a mensagem longa quebra em várias linhas, a cor de fundo vai na linha inteira, e de 5 a 15 min o vinho clareia até o vermelho.

**Como a linha ficou.** Enquanto a mensagem é a última, ela gira o spinner do npm (os mesmos quadros `⠋⠙⠹⠸⠼⠴⠦⠧⠇⠏` do menu), um quadro a cada 200 ms:

    #12 vcpkg: -- Building arm64-android36-dbg 15:05:07 ⠙

Quando chega a próxima linha do log, ela termina no mesmo lugar:

    #12 vcpkg: -- Building arm64-android36-dbg 15:05:07 15:19:22 +14:15 31:12;

O `#12` conta mensagens, não linhas da tela: uma mensagem comprida quebra e continua embaixo, com o mesmo número. A hora do fim é o carimbo da próxima linha; a duração é a diferença entre os tempos do build das duas (o `0:42` do carimbo, que não dá a volta à meia-noite como a hora do dia); o último número é o tempo do build naquele momento. A última mensagem termina quando o build acaba, com o tempo total. Uma linha vazia do log (a que separa os passos) que chega com uma mensagem aberta espera ela terminar, para não aparecer no meio. Embaixo de tudo continua o chão (a fase, o `[n/m]` do ninja, avisos, erros e o cronômetro).

**As cores.** O fundo da linha inteira sai de uma tabela de quatro paradas: verde em 0, amarelo em 2:30, vinho escuro em 5:00 e vermelho 255 (`rgb(255,0,0)`) de 15:00 em diante; entre duas paradas, a mistura das duas, proporcional ao tempo. O termcolor (a biblioteca de cores que já usávamos) escreve cores de 24 bits, mas a cor é um parâmetro de *template* (`termcolor::on_color<94, 18, 36>`): ela tem de ser conhecida quando o programa compila. Por isso a tabela de tons (um a cada 15 s, 61 ao todo) é montada **na compilação**: uma função `constexpr` calcula a cor de cada tom, e um `std::index_sequence` gera os 61 ponteiros de função. Nada é calculado nem alocado durante o build (a regra 11). Para cada tom, o texto é preto ou branco, pelo brilho da cor (a fórmula que pesa o verde mais que o vermelho e o azul, como o olho). O vermelho dos erros e o amarelo dos avisos sumiriam nesses fundos, então eles viraram peso: passo em negrito, erro em negrito e sublinhado, aviso sublinhado. Enquanto a mensagem gira, o fundo dela já muda com o tempo que ela está levando: o `-- Building` do vcpkg vai ficando amarelo e depois vinho diante dos seus olhos.

**Como a linha é redesenhada no lugar (comandos do terminal).** O terminal entende sequências que começam com o caractere ESC (`\x1b`). As que a tela usa: `ESC[3A` sobe o cursor 3 linhas, `ESC[J` apaga do cursor até o fim da tela, `ESC[H` leva o cursor ao canto de cima. A cada 200 ms o maestro sobe até o começo da mensagem aberta, apaga dali para baixo (ela e o chão) e escreve os dois de novo com o próximo quadro do spinner. Para saber quantas linhas subir, ele precisa saber quantas linhas da tela a mensagem ocupa: as colunas dela divididas pela largura. Há um detalhe: quando uma linha enche exatamente a última coluna, cada terminal deixa o cursor num lugar diferente (uns já pulam de linha, outros não). Nesse caso o maestro acrescenta um espaço, e a conta fica a mesma em todos: `colunas / largura + 1`.

**A pinça e o Ctrl+roda.** Os dois mudam o tamanho da fonte, e com ele o número de colunas do terminal. A tela guarda as últimas 512 mensagens terminadas e, a cada linha e a cada tick, compara a largura de agora com a do último desenho. Se mudou, ela apaga a tela (`ESC[H ESC[J`) e desenha de novo as últimas mensagens que cabem nas linhas do terminal, a aberta e o chão, já na largura nova. Não depende do terminal refazer as quebras sozinho (o Termux refaz, o xterm não).

**Ctrl+C e o `maestro tail`.** O primeiro Ctrl+C tira a mensagem aberta e o chão, escreve o aviso "stopping the run", e eles voltam embaixo do aviso. O segundo (o build continua sozinho) e o fim do `maestro tail` deixam a última mensagem com `…` no lugar do spinner. O `maestro tail` lê as linhas do `tail -F` e não tem um relógio próprio: nele o spinner e a largura nova só andam quando chega uma linha.

**O código.** Está em `src/ui/buildview.cpp`. Cada linha do log vira uma `Message`; uma que terminou vira `Done`, e uma linha vazia vira `Blank`; o histórico é um `std::variant<Done, Blank>` tratado por `std::visit`. Os testes (`tests/test_buildview.cpp`, 9 novos) refazem a tela a partir do que o maestro escreveu, interpretando esses comandos ESC, e conferem a linha aberta, a terminada, a linha vazia adiada, o `clear` e o `leave`, a quebra de uma mensagem longa e o redesenho numa largura nova, além das cores de cada parada. Prova: o `native maestro self test` no celular, 213 testes passando, sem aviso do compilador.

## 7 dez 2026

### `maestro help adb`, e a escada de `if` do leitor de comandos virou tabela

Pedidos: "registra isso no maestro help adb" (o aviso de que um `adb connect` à mão, além da conexão do mDNS, lista o celular duas vezes) e "fix" (o leitor da linha de comando ainda era uma escada de `if`), com a regra que veio junto: "variant com ponteiro de função ou lambda e array constexpr, não std::function que ocupa heap", e depois "também chamados por template e constexpr e constexpr std::function podem, desde que não ocupem heap ou excesso de ciclos" (as duas foram para a regra 11 do `CLAUDE.md`).

**A página `maestro help adb`.** Ela conta, em inglês como o resto da ajuda:
- **Como o maestro acha o celular:** a ordem do `Adb::serial` (`src/phone/phone.cpp`): o `-P`, a porta lembrada, a varredura das portas do celular, o `native --adb`, o mDNS e por fim a pergunta. E todo comando do adb que o maestro manda ao celular leva `-s <serial>`, então a conexão duplicada não o atrapalha. Ela só quebra os comandos digitados à mão.
- **O pareamento:** só uma chave pareada conecta. Com outra chave, o `adb connect` diz apenas "failed to connect", mesmo na porta certa (foi o que aconteceu hoje com o adb do Fedora).
- **O adb à mão:** a conexão sozinha pelo mDNS, a duplicata que um `adb connect` cria e o "more than one device/emulator" que vem dela. Antes, `adb devices`; se aparecer duas vezes, `adb disconnect IP:PORT`.

**Como `help adb` virou uma palavra.** O primeiro jeito que pensei foi pôr um campo `topic` na struct `Simple` (a das palavras sem letras, como `tail` e `stop`). Testei antes no clang 23: com `-Wextra`, todo `Simple{Word::kTail}` passaria a avisar `missing field 'topic' initializer`. Ficou assim: `help adb` é um valor do enum, `Word::kHelpAdb`, e uma tabela `constexpr` em `src/app/commands.cpp` (`kTopics`) diz "depois de `help`, a palavra `adb` transforma o comando em `kHelpAdb`". Um tópico novo é uma linha nessa tabela, o texto em `options.cpp` e um `case` na `Session`. `maestro help x` é recusado com a lista dos tópicos (`x is not a topic of help: maestro help [adb]`), e `maestro help adb B -x` mostra a página e depois compila, como as outras palavras.

**A escada do `LineParser::run()`.** Era `if (word == "change") … else if (word == "again") … else if …`, oito casos. Virou a tabela `kCommandWords`: cada linha é a palavra e um **ponteiro para membro** da classe (`&LineParser::change`, `&LineParser::test`…). O `run()` procura a palavra na tabela com `std::ranges::find` e chama `(this->*found->read)()`. Por que ponteiro para membro e não `std::function`: o ponteiro é um valor fixo, conhecido na compilação, e cabe num `constexpr`. O `std::function` guarda o que chama num objeto que pode ir para o heap e não é `constexpr`. O `is_command()`, que era uma corrente de `||` com os mesmos oito nomes, agora lê a mesma tabela (`std::ranges::contains`): os nomes ficam num lugar só. Um detalhe de C++: a tabela fica dentro de uma função membro estática (`command_words()`), porque é só dentro de uma função membro que a classe já está "completa" e o compilador aceita apontar para membros declarados mais abaixo.

Ficaram de fora duas escadas menores do mesmo arquivo: o `change()` (as formas de escrever a pasta: `-C x`, `-Cx`, `--directory=x`, `x`) e o `repeat()` (dois casos). O agente que procura escadas no OwlView foi avisado para não mexer nestes arquivos ao mesmo tempo.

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

**Correção de 2026-12-22** (pedido: "Faz a compilação do maestro usar unity"). Os blocos eram listados, mas nunca compilados. O CMake procura módulos do C++ (`import`) em todo arquivo C++20 ou mais novo, e um arquivo que passa por essa busca fica fora do unity, sem nenhum aviso. O maestro não usa módulos, então a busca foi desligada no `CMakeLists.txt`, e agora o configure para com uma mensagem se ela voltar. Medido em 2026-12-22 num PC de 4 núcleos (RelWithDebInfo, sem ccache, com o PCH): o build do zero cai de 214 s para 97 s (CPU de 801 s para 332 s); em troca, editar um arquivo só recompila o bloco dele (de 9,6 para 12,2 s num da `ui/`, de 10,6 para 17,0 s num da `steps/`). O ganho no celular ainda não foi medido.
