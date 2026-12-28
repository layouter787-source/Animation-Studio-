---
name: criar-pincel
description: Cria, melhora ou retira pincéis da app Animation Studio (C++, studio_library.hpp), do pedido ou da imagem de referência até à amostra e aos testes. Usa sempre que o dono pedir um pincel novo, mandar uma imagem e disser "quero um pincel assim", disser que um pincel está feio, falso, "com bolinhas" ou "parece carimbo", ou falar em textura, lápis, tinta, nuvem, fumo, fogo, água, relva, luz ou lua para pintar, mesmo sem dizer a palavra "pincel".
---

# Criar um pincel

O dono anima no telemóvel e quer pincéis melhores do que os do Procreate, nativos e rápidos num Redmi A5. Fala com ele em português, curto e sem jargão.

Trabalha no ramo indicado no `CLAUDE.md` do repositório e segue as regras de lá. Os caminhos abaixo partem de `app/src/main/cpp`.

## O que torna um pincel bom para ele

- **Calculado, nunca uma imagem.** Assim fica nítido em qualquer zoom e não pesa. Se ele importar um PNG ou um pacote de pincéis, usa-o para perceber o aspeto e refaz o pincel com contas.
- **Estudar, não copiar.** As imagens mostram como a luz, a matéria e o gesto funcionam. O código e o desenho são nossos.
- **A física em vez do símbolo.** Numa nuvem importa a densidade, a beira desfeita e a luz de cima, não um contorno de nuvem. Já recusou nuvens de bolinhas e pincéis que pareciam desenhos colados. Pergunta-te o que faz aquela coisa ter aquele aspeto e calcula isso.
- **A cor é a que ele escolhe.** Sombra e luz saem dela. Exceção: quando a cor é a própria matéria, como no fogo.
- **Só o nome do pincel aparece na app**, em português, sem dizer de onde veio a ideia.

## Passos

### 1. Olhar para a referência
Vê a imagem com atenção e resume numa ou duas frases o que a define: beira (seca, macia, comida), densidade (cheia, em véu, com falhas), luz (de onde, quanto), direção (vira com o traço ou fica de pé), repetição. Se o pedido for claro, avança sem perguntar.

### 2. Procurar o que já existe
Lê em `studio_library.hpp` a função `make::` mais próxima e os pincéis dela. Muitas vezes o pincel novo é uma linha.

| O que se quer | Por onde começar |
|---|---|
| Caneta, tinta lisa | `make::pen`, `make::nib` |
| Lápis, carvão, giz | `make::pencil`, `make::dabs` com papel |
| Tinta com cerdas, aquarela | `make::bristle`, `make::wet` |
| Salpicos, poeira, faíscas | `make::spray` |
| Coisas repetidas: folhas, erva, estrelas | `make::stamp` + forma em `studio_shapes.hpp` |
| Padrão ao longo da linha: corrente, renda | `make::line` + forma |
| Volume com sombra e luz | envolver em `make::solid` |
| Nuvem, fumo, névoa, fogo, luz | `make::cloud`, `silk`, `fire`, `light` |

Se ele se queixa de um pincel que já existe, começa pelos números dessa linha antes de escrever código novo.

### 3. Escrever
- Uma linha em `kBrushes`, junto da sua categoria. Id no estilo `categoria.nome`, sem acentos; nome único; tamanho até 300.
- **Um id publicado não muda nem se reaproveita**, porque os projetos gravam-no. Antes de retirar um pincel, confirma que os desenhos feitos com ele continuam a abrir, e diz-lhe o que acontece se não.
- Só cria uma forma, caminho ou tom novo quando os números não chegam. Aí:
  - Cada toque e cada forma dependem da semente e da posição no traço, **nunca do comprimento total**. É isso que deixa pintar só a ponta enquanto ele desenha; se dependerem, o traço volta a ficar lento.
  - As contas dos toques vivem em dois sítios, `studio_dabs.hpp` (CPU) e `studio_gldabs.hpp` (GPU). Muda os dois.
  - Desenhos pesados (como a Lua) calculam-se uma vez, no fio que arranca com a app.

### 4. Ver antes de mostrar
```bash
bash <pasta desta skill>/scripts/amostra.sh app/src/main/cpp <saida.png> <id> [outro id para comparar]
```
Cada linha da folha mostra o pincel em papel branco, em fundo escuro e ampliado (quatro vezes; duas nas formas espalhadas). `COR=ff7a18` muda a cor. Põe ao lado o pincel mais parecido da biblioteca.

Se à primeira vista não se distingue do vizinho, não o acrescentes: são mais de 260 pincéis e um repetido só atrapalha a procura. Dá-lhe algo próprio (mistura de formas, outro movimento, outra luz) ou diz ao dono que o que já existe serve, com outros números.

Abre a imagem e sê exigente: vê-se repetição? há bolinhas ou fios nas junções? num traço só, fica cheio ou quase vazio? o tamanho faz sentido? parece a matéria ou um carimbo dela? Corrige e repete até não teres nada a apontar. É melhor gastar aqui três voltas do que ele receber um pincel fraco.

### 5. Testar
Compila e corre, ao mesmo tempo, a partir de `app/src/main/cpp`:
- `studio_library_test`: ids e nomes únicos, tudo pinta, geometria válida.
- `studio_gpu_test` (comando no `CLAUDE.md`): GPU igual à CPU, e pintar aos poucos igual a pintar de uma vez, em todos os pincéis.
- `studio_ui_test`, se mexeste no painel ou nas categorias.

Se o pincel é pesado (milhares de peças por traço), mede o tempo por imagem no princípio e no fim de um traço comprido. Tem de ser parecido.

### 6. Entregar
Manda a folha de amostras e diz, em poucas linhas: o nome e a categoria do pincel, o que o faz parecer real, e o que falta. Diz sempre que foi visto só no computador, porque só o telemóvel dele confirma a velocidade e o toque.

Se ele pediu para pôr na app, faz commit e envia; um envio novo cancela a compilação anterior, por isso junta tudo num só. Avisa-o quando ficar verde.
