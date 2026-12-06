# maestromcp: o MCP do maestro sem o programa

Um servidor MCP local (stdio), no molde do `buildmcp` do OwlView. Pedido do
usuário em 2026-12-05: "faz igual no owlview e um mcp extra no programa em
si mas também um sem o programa". Este é o "sem o programa": funciona com o
`maestro` ausente, quebrado ou velho, porque lê o que o maestro deixa no
disco e compila o próprio maestro. O "no programa" é o `maestro mcp`.

**Nada é copiado do CLAUDE.md:** as regras duras (as instruções e o recurso
`maestro-standalone://rules`) e os títulos das falhas conhecidas são lidos
dele em tempo de execução. O único código copiado é o `phone.py`, do
`buildmcp` (os scripts de um projeto ficam no projeto).

## Ferramentas

| Ferramenta | O que faz | Muda algo? |
|---|---|---|
| `status` | o projeto lembrado (`maestro.yaml`), o último build, as execuções vivas, o log mais novo, e se o maestro instalado é mais velho que `src/` | não |
| `phone_status` | adb, status térmico (2+ é quente), temperaturas, memória livre, se um build pesado pode começar | não |
| `run_log` | o `maestro tail` sem terminal: as linhas novas desde o `offset` da chamada anterior, e as falhas conhecidas nelas | não |
| `run_stop` | o `maestro stop`: SIGTERM no grupo do worker mais novo (ele desfaz o boost) | sim |
| `self_build` | compila o maestro no Termux nativo, em segundo plano, sempre `build && ctest && install` com `-j 3`; recusa fora do celular, com outro job pesado ou com o celular quente | sim |
| `self_build_status` | o log dele, se roda ou com que código saiu | não |
| `cloud_runs` / `cloud_run` | o `maestro.yml` no GitHub: as execuções, os passos que falharam e as linhas do log que dizem por quê | não |
| `cloud_dispatch` | o `maestro.yml` num branch (gasta minutos; os PRs não o rodam) | sim |
| `diagnose` | um log contra as falhas que o CLAUDE.md conhece (o `__int128` e o `clock_cast` da libc++, o `qsort_r` da nuvem) | não |
| `notify` | uma notificação do Termux | sim |

**O que ele não faz, de propósito:** push, merge, apagar caches, trocar a
plataforma da nuvem, começar um build do projeto (isso é do `maestro mcp`,
que usa as regras do próprio maestro).

## Onde o maestro guarda as coisas

- O projeto: `$MAESTRO_PROJECT`, senão o `project:` do
  `$XDG_CONFIG_HOME/maestro/maestro.yaml` (ou `~/.config/…`, ou o da home do
  Termux, que o maestro nativo usa quando o servidor roda no proot).
- As execuções: `<projeto>/logs/buildApk-*.log`, com o `.pid` do worker; um
  pid só conta se o `/proc/<pid>/cmdline` tem o `--native-rerun`.
- Os builds do próprio maestro: `logs/self-*.log` aqui (ignorados pelo git).

## Rodar e testar

O `.mcp.json` da raiz o registra como `maestro-standalone`. As dependências
(`mcp` 2.x e `pyyaml`, as mesmas do `buildmcp`) vêm do cabeçalho PEP 723 do
`server.py`, fixadas no `server.py.lock` (`uv lock --script
maestromcp/server.py --upgrade`). Roda no Python 3.15 do uv, como o
`buildmcp`.

- Testes: `uv run --python 3.15 --with pyyaml --with 'mcp>=2.3,<3' python -m unittest discover -s maestromcp/tests -t .`
- O servidor de verdade pelo stdio: `uv run --script maestromcp/tests/smoke.py`
  (`--network` também chama o `cloud_runs`).
- Tipos: pyright strict, 0 erros.

## O outro: `maestro mcp`

O servidor dentro do programa (`src/app/mcp.cpp`), registrado no `.mcp.json`
como `maestro` (o `maestro` instalado no PATH). Ferramentas: `status`,
`build` (as letras do build, sempre em segundo plano com `-B`), `again`,
`log` (com `offset`, e `which=test` para os testes), `stop`, `unfreeze`,
`test` (na nuvem por padrão, `local` com `only`), `project` e `usage`. Cada
uma roda o próprio maestro, então as recusas e as regras são as dele.
