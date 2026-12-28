# Modo Studio

Pedido do dono em 27 e 28/12/2026: faixas como no CapCut, "uma suíte completa", tudo sem sair da app. Se um projeto tem uma ou várias animações,
o dono deixou à escolha de quem constrói ("depende do que for melhor"): **várias**. O dono tem um PDF, `Modo_Studio_Especificacao_Completa.pdf`, que **não está em nenhum ramo deste repositório** (procurado em 28/12/2026). O que se
sabe dele vem do resumo no ramo `claude/modo-studio-deteccao` (`docs/MODO_STUDIO.md`). O próprio dono diz que a ideia não está bem estruturada e que é
preciso estruturá-la: a secção seguinte é a proposta, **à espera do sim dele**.

## O que o PDF pedia, arrumado
A regra: **no Desenho desenha-se; no Studio dá-se vida ao que já está desenhado, sem redesenhar.** O Studio tem três partes, todas na mesma timeline:

| Parte | O que faz | Do PDF |
|---|---|---|
| Montagem | cenas, vídeo, imagens, som e texto em pedaços | (pedido à parte: CapCut) |
| Personagem | ossos sobre o desenho, dobrar braços e pernas, malha | ossos, IK, malha, rig direto |
| Palco | câmara com profundidade (camadas mais perto e mais longe), cenário, céu de dia e de noite | câmara 3D tipo prisma, céu 3D |

- **Tradicional, híbrido e com ossos** deixam de ser modos: uma camada pode ter ossos e, em qualquer frame, um desenho novo por cima. Propõe-se não fazer
  a deteção automática (o limite dos 85 %) nem as três etiquetas de cor: ninguém tem de saber em que "modo" está. Chega um sinal de osso na camada que os tem.
- **Um motor de keyframes** para tudo (`studio_motion.hpp`).
- Não é do modo Studio e fica noutra lista: entrar com Google, primeiros passos, zoom até 800 %, partilhar pincéis por QR, grade.

## Para quê
Montar o filme inteiro (cenas desenhadas, vídeo, imagens, som, texto) e corrigir uma cena sem exportar nem voltar a importar.

## O que se vê
- Um projeto, duas vistas. O botão da claquete troca entre **Desenho** (o que há hoje) e **Studio**.
- Em cima o filme; em baixo a timeline: agulha parada ao centro, a fita corre por baixo dela, dois dedos esticam o tempo.
- Botões de baixo conforme o pedaço escolhido: cortar, duplicar, velocidade, movimento, volume, apagar.
- Tocar duas vezes numa animação abre-a no Desenho; ao voltar, o Studio já mostra a mudança.

## As peças
- **Animação**: camadas, desenhos, som, câmara e fps próprios. É o `pdoc::Doc` de hoje.
- **Pedaço** (`film::Piece`): um bocado de uma animação, vídeo, imagem, som ou texto. Guarda de onde vem, que parte mostra, a velocidade, o volume, a
  opacidade e o movimento. A mesma animação pode estar em vários pedaços: corrige-se uma vez e muda em todos.
- **Faixa** (`film::Lane`): a principal (pedaços colados, sem buracos), as de cima (ficam onde se põem, com fundo transparente) e as de som.

## Regras
- O tempo do filme conta-se em amostras de som (48 000 por segundo): inteiros, sem erros a acumular, e qualquer fps cabe lá.
- Cortar e aparar não estragam nada: muda só a parte que se mostra, e pode voltar a esticar-se até ao que existe.
- Os keyframes de um pedaço contam-se no tempo do que ele mostra: cortar, aparar ou mudar a velocidade não os desencontra da imagem.
- Numa faixa nunca há pedaços uns por cima dos outros.
- Cada gesto é um passo de desfazer. O desfazer do Studio e o do Desenho são separados.
- Uma animação não pode conter o filme onde está.

## No ficheiro
Os ids de camadas e desenhos já são únicos no projeto. Cada animação passa a ter os seus registos `Meta`, `Frames` e `Extra` com chave própria; a primeira fica na
chave de sempre. Um projeto antigo é um projeto com uma animação, e grava-se igual enquanto não se usar o Studio. O filme é um registo `Extra`.

## Velocidade (Redmi A5)
- Só se pinta o que está debaixo da agulha; as animações usam as texturas que o Desenho já guarda.
- Vídeo: o descodificador do telemóvel, diretamente para uma textura; para rever, uma cópia pequena feita ao importar. Quantos vídeos aguenta ao mesmo
  tempo **mede-se no telemóvel** antes de prometer.
- Ao exportar volta-se sempre ao original.

## Ordem
1. `studio_film.hpp`: o motor da timeline, com testes.
2. Várias animações no mesmo ficheiro, e o filme gravado.
3. O ecrã do Studio: ver, correr a fita, escolher, cortar, aparar, mover. Com animações, imagens e som.
4. Exportar o filme.
5. Vídeo na timeline. 6. Texto, velocidade, transições. 7. Personagem: ossos e malha. 8. Palco: câmara com profundidade, céu. 9. Efeitos.

## Caminhos considerados
1. Várias animações num projeto: permite um filme inteiro. **Escolhido.**
2. Uma animação por projeto e o Studio à volta dela: mais simples, mas um filme com cenas obrigaria a exportar e importar.
3. Faixas de vídeo dentro do Desenho: mistura frames com segundos e enche a área de desenho. Posto de parte.
