---
name: continuar
description: Retoma o Animation Studio sem reler conversas antigas. Usar no início de qualquer sessão neste repositório, quando o dono disser "continua", "onde ficámos", "/continuar", e sempre que se acabar uma tarefa (para atualizar o mapa).
---

# Continuar o Animation Studio

A conversa perde-se; estes dois ficheiros não. O que não estiver neles não se sabe na próxima sessão.

| Ficheiro | Responde a |
|---|---|
| `CLAUDE.md` (já carregado) | Como a app é feita, as regras do dono, os erros a não repetir |
| `docs/ESTADO.md` | Onde ficámos, o que o dono decidiu, o que falta e por que ordem |

## Ao começar

0. O trabalho está no repositório `layouter787-source/Animation-Studio-`, ramo `claude4-cpp`. Se a pasta não estiver cá, ir buscá-la; se estiver noutro ramo, mudar para esse. Os caminhos abaixo partem da raiz dele. Se o `CLAUDE.md` não tiver sido carregado, lê-lo também.
1. Ler `docs/ESTADO.md` todo e correr `git log --oneline -8`. Mais nada: nem o código todo, nem conversas antigas.
2. Abrir só os ficheiros da parte em que se vai mexer. Procurar com grep pelo nome que o `CLAUDE.md` dá e ler o pedaço, não o ficheiro inteiro.
3. Se o dono falar de algo que não está no mapa, procurar no `git log` antes de lhe perguntar.
4. Começar a trabalhar, sem resumir o mapa ao dono.

## Ao acabar cada tarefa, no mesmo commit

1. `docs/ESTADO.md`: mudar "Agora", riscar o que ficou feito, juntar o que o dono pediu ou decidiu, com as palavras dele quando contam.
2. `CLAUDE.md`: só se mudou a forma como algo funciona, ou se um erro ensinou uma regra. Corrigir a linha que existe em vez de juntar outra.
3. Tirar o que deixou de ser verdade. `ESTADO.md` fica abaixo de 120 linhas: o que está feito resume-se, os pormenores estão no `git log`.

## Gastar pouco

- Respostas curtas, em português simples. O dono não programa.
- Saídas de comandos com `tail` ou `grep`; imagens reduzidas e juntas numa só.
- Quando a conversa estiver comprida e o assunto mudar, atualizar o mapa e sugerir uma sessão nova com "/continuar".

## Ferramentas

- `bash .claude/skills/continuar/testar.sh` corre todos os testes (4 de cada vez, uns 5 minutos: em segundo plano). Com nomes corre só esses: `testar.sh ui pick lang`.
- `bash .claude/skills/continuar/testar.sh gpu` corre o teste da placa gráfica.
- `bash .claude/skills/continuar/apk.sh <pasta>` espera pelo CI do commit atual e traz o APK assinado (uns 15 minutos: em segundo plano).
- `ferramentas/video/LEIAME.md` diz como se fazem os vídeos com o ecrã verdadeiro da app.
