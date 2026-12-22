# A aba Mcp do maestro (2026-12-22)

## Intenção

O item **Mcp** do `AutorTodo.md`: "uma interface gráfica com todos os MCP, para ativá-los ou não manualmente, e configurações também, e mostrar o log, quem está conectado a tal MCP e qual é o endereço. Lembrando que deve ser feita uma interface para os próprios agentes, sobre administração e uso dos MCP e do próprio app em si."

Pedido em 2026-12-22 ("termina o mcp do maestro com interface"). O desenho abaixo foi aprovado ("pode fazer"), com uma condição: "não esquece do clangd e repl no trabalho". Todo arquivo C++ tocado passa pelo clangd sem diagnóstico, e um trecho novo de lógica é experimentado antes no `clang-repl`.

## Objetivos

1. **A aba Mcp no menu** (FTXUI): uma lista dos servidores MCP, agrupada por projeto. Cada linha mostra:
   - o nome;
   - de onde vem: o `.mcp.json` do projeto, ou o plugin;
   - o estado: ligado, desligado ou esperando aprovação;
   - se roda agora: o PID e a sessão do Claude que o abriu;
   - o endereço: o comando com os argumentos (stdio) ou a URL (http).
2. **A página de um servidor** (Enter numa linha):
   - a configuração, só leitura: o comando, os argumentos e as variáveis de ambiente (só os nomes, nunca os valores);
   - quem o abriu: cada sessão do Claude que o roda, com o PID e a pasta;
   - o fim do log mais novo, com rolagem;
   - o botão de ligar e desligar.
3. **Ligar e desligar** um servidor de `.mcp.json`: grava a escolha no `.claude/settings.local.json` do projeto, nas chaves `enabledMcpjsonServers` e `disabledMcpjsonServers` (as mesmas que o Claude Code grava no diálogo de aprovação), e avisa que vale na próxima sessão.
4. **Para os agentes:**
   - as palavras `maestro mcp list`, `maestro mcp on <nome>`, `maestro mcp off <nome>` e `maestro mcp log <nome>`, com `-C <projeto>` opcional;
   - no `maestro mcp` (o servidor), as ferramentas `mcp_list`, `mcp_toggle` e `mcp_log`, que rodam essas palavras como as outras ferramentas dele fazem.
   - `maestro mcp` sem palavra continua sendo o servidor (o `.mcp.json` o chama assim).

5. **A lógica também em WebAssembly** (o usuário, 2026-12-22: "usa c++ webassembly tbm", e, perguntado, "só a lógica em wasm"). O catálogo puro compila com o emcc (Emscripten 7.0.5), e os testes dele rodam no Node. Ele lê o `.mcp.json`, junta as settings, calcula o slug do log e grava a escolha de ligar e desligar. Não há página nem servidor: é a prova de que o código é portável. A tela, o `/proc` e as palavras ficam fora do wasm.

6. **Valores de variáveis para os agentes, com segurança** (o usuário, 2026-12-22: "e também para ajudar a expor o valor de variáveis para os agentes com segurança"; perguntado quais: "os dois"). São dois conjuntos:
   - as variáveis de ambiente de cada servidor MCP;
   - as do próprio maestro: o projeto, o preset, a porta do adb, o tema, o build em curso.

   Palavras e ferramentas:
   - `maestro mcp env <nome>`, com a ferramenta `mcp_env`;
   - `maestro vars`, com a ferramenta `maestro_vars`.

   **A regra de mascarar roda no módulo WebAssembly:**
   - O maestro chama o `node` com o módulo compilado sem sistema de arquivos e sem rede (`-sFILESYSTEM=0`). Os pares nome/valor entram pelo stdin, nunca por arquivo nem por argumento.
   - Mostra o valor inteiro só de uma lista de nomes inofensivos (`PATH`, `HOME`, `LANG`, `TERM`, `PREFIX`, `TMPDIR`, `SHELL`, `USER`…) e das variáveis do maestro marcadas como públicas.
   - Um nome com cara de segredo (`TOKEN`, `KEY`, `SECRET`, `PASS`, `AUTH`, `COOKIE`, `CREDENTIAL`, sem diferença de maiúsculas) mostra só o tamanho e os 8 primeiros hexadecimais do SHA-256.
   - O resto mostra os 4 primeiros e os 4 últimos caracteres, o tamanho e o hash. Um valor de menos de 12 caracteres mostra só o tamanho e o hash.
   - Sem o `node` ou sem o módulo, o maestro recusa mostrar valores (diz só "definida, N caracteres"). Nunca cai para o valor cru.
   - O SHA-256 é uma implementação própria em C++ puro, no mesmo arquivo da regra, porque o módulo não tem OpenSSL.

## Não objetivos

- Os conectores do claude.ai (Gmail, Figma, Drive…): não rodam aqui nem deixam log no celular.
- Iniciar ou parar o processo de um servidor: quem os abre é a sessão do Claude.
- Editar o comando de um servidor.

## Antiobjetivos (falha mesmo funcionando)

- Escrever no `.mcp.json`: ele está no git.
- Matar o servidor de uma sessão em uso.
- Mostrar o valor cru de uma variável que não esteja na lista de inofensivas: tudo o mais passa pela regra de mascarar (objetivo 6).
- Apagar uma chave que o usuário pôs à mão no `settings.local.json`: a gravação muda só as duas listas.

## De onde vem cada dado

| Dado | Fonte |
|---|---|
| Os projetos | os mesmos da aba Projects (as pastas de `~/projects`) e a árvore do próprio maestro |
| Os servidores de projeto | o `mcpServers` do `.mcp.json` na raiz de cada projeto |
| Os servidores de plugin | os plugins ligados (`enabledPlugins` do `~/.claude/settings.json`), no `.mcp.json` ou no `plugin.json` (`mcpServers`) do plugin no cache (`~/.claude/plugins/cache/...`). Ficam só leitura: ligam e desligam com o plugin |
| Ligado ou desligado | `disabledMcpjsonServers` ganha de `enabledMcpjsonServers` e do `enableAllProjectMcpServers`, em qualquer arquivo de settings: o do usuário, o do projeto e o local. Fora de todas as listas: "esperando aprovação" |
| Rodando agora | o `/proc`: um processo cujo `cmdline` bate com o comando e os argumentos do servidor; subindo pelos pais, o processo `claude` que o abriu e a pasta dele (`/proc/<pid>/cwd`) |
| O log | o arquivo mais novo de `~/.cache/claude-cli-nodejs/<slug>/mcp-logs-<nome>/`. O `<slug>` é o caminho do projeto com cada caractere fora de `[A-Za-z0-9]` trocado por `-`. Como a home tem dois caminhos (`/home/joao` e `/data/data/com.termux/files/home`), os dois slugs são procurados e vale o mais novo |

## Abordagens

1. **Escolhida: tudo em C++ no maestro.** A tela, as palavras da linha de comando e as ferramentas do `maestro mcp` leem o mesmo modelo (uma classe de dados testável). É o padrão da casa: as ferramentas do `maestro mcp` já rodam as palavras do programa, e a regra 9 do `CLAUDE.md` pede uma classe que o agente use.
2. **No `maestromcp/` (Python).** Seria mais rápido de escrever, mas a tela é do programa em C++, e a lógica ficaria duplicada.
3. **Só o `claude mcp list`.** Ele não diz qual processo roda nem lê o log, demora segundos por chamada (Node) e não liga nem desliga sem o diálogo.

## Restrições da casa

Do `CLAUDE.md` do maestro:
- **Regra 11:** tabelas `constexpr` em vez de escadas de `if`; o estado do servidor é um `std::variant`.
- **Regra 10:** `Mutex` com `MAESTRO_GUARDED_BY`, se houver thread.
- **Leituras externas** (o `/proc`, os arquivos) atrás de uma interface que os testes trocam. Nenhum teste lê o `/proc` real.
- **Testes:** Catch2 para a lógica pura (ler o `.mcp.json`, juntar as settings, o slug, achar o processo numa tabela falsa); GoogleTest para as palavras e as ferramentas com o `Runner` falso.
- **Arquivos novos** entram nas listas do `CMakeLists.txt` e no `docs/file-index.md`; a decisão entra no `docs/design.md`.
- **Prova:** `native maestro self test` no commit que vai para a `main`. Antes disso, um PR em rascunho no branch `claude/mcp-tab`.

## Deixado para quem constrói

- Os nomes das classes e dos arquivos.
- O texto exato de cada linha da tela.
- A ordem da aba no menu (segue a ordem do `AutorTodo.md`).
- O tamanho do trecho de log mostrado.
