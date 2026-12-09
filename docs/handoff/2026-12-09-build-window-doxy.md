# Handoff: a janela do build e o `maestro doxy` (2026-12-09)

Para a sessão (na nuvem ou local) que o João abrir depois de compilar no celular.

## Onde está

- Branch `claude/build-window` (a `main` está no `4ce293a`, ancestral dela: o push é fast-forward).
- O que tem: a janela do build (`BuildWindow`, `BuildPage`, o esqueleto de janelas `Shell`, a `Palette`/`ScreenLook` em 24 bits), o `Front` em `start`/`after`, o `maestro doxy [open|close]` (`DoxyHost`), o `B -d` abrindo a documentação no fim e o item Docs do menu. Decisões em `docs/design.md` (as duas últimas entradas).
- Nuvem (`maestro.yml`, Linux, libstdc++): verde no `4e5dcbc` (a janela, 48425258296). A execução do último commit da branch foi disparada (48429207159, o `d10f12b` com o doxy e o Docs) e não foi conferida antes de o proot fechar.
- **O build nativo do celular (libc++) ainda não rodou nesta branch.** O João vai rodá-lo no Termux, com o proot fechado (o celular estava lento).

## O que o João roda no Termux

A partir do checkout, visto do Termux (`$PREFIX/var/lib/proot-distro/containers/fedora/rootfs/home/joao/projects/maestro-build`, na branch `claude/build-window`):

```sh
maestro self test
```

É a cadeia da regra 5: os testes na pasta deles e o ctest, depois o programa e o install. O log fica em `logs/self-<data>.log` e termina com `== exit N`.

## O que a sessão faz com o resultado

A branch foi para a `main` em 2026-12-09 só com a nuvem verde (48429207159, o `d10f12b`): o João escolheu não esperar a prova nativa ("Push já, só com a nuvem"). O build do celular confirma depois:

1. **Verde** (`== exit 0`): nada a consertar; apague este handoff.
2. **Vermelho no celular:** conserte num commit seguinte na `main` (com o `maestro self test` verde dessa vez). Os erros que só a libc++ dá estão no `CLAUDE.md`; o que é novo aqui e pode faltar na libc++ 21: `std::string::contains`, `std::ranges::contains`, `sigtimedwait` (bionic, API 23+), a `std::jthread` com `stop_token` (já usada antes).

Depois, para o João ver funcionando no celular:

- `maestro B` num terminal do Termux: abre a janela. Teste Lock (rolar para cima destrava; End ou Lock voltam), Pause e Resume (o Resume continua no mesmo log), Background (o terminal volta e o build segue; `maestro tail` acompanha) e o Ctrl+C (abre o modal do Exit).
- `maestro doxy`: abre o Firefox na documentação (`build/*/doc/html`; sem ela, `maestro B -d`). `maestro doxy close` para o host.

Ao terminar, apague este handoff no commit da correção. Os itens feitos já saíram do `AutorTodo.md` para o `AutorDone.md` (o João pediu: "apaga o que ja foi feito"); se algo não funcionar no celular, diga isso no `AutorDone.md`.
