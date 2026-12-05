# Handoff: compilar o LLVM 23 no Termux nativo e no proot

Para o Claude Code local, no celular. Apague este arquivo no commit que registrar o resultado.

Prompt para colar:

> Leia o `CLAUDE.md` e o `docs/llvm23-plano.md` do maestro-build e execute o plano, na ordem: primeiro o Termux nativo (passos 1 a 8), depois o proot. Rode tudo no Termux pelo `native`, numa janela tmux, com o log num arquivo. Respeite cada ponto de parada: se um passo falhar ou a correção pedir algo fora do plano, pare e me pergunte. Não troque o `~/llvm-22`, o preset, o triplet nem o `maestro.yml`. No fim, me diga o tempo de cada passo, o tamanho do `~/llvm-23` e o resultado do build de prova do maestro, e registre isso no `docs/llvm23-plano.md`.
