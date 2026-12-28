# Modo Studio

Pedido do dono em 27 e 28/12/2026: faixas como no CapCut, "uma suíte completa", tudo sem sair da app. Se um projeto tem uma ou várias animações,
o dono deixou à escolha de quem constrói ("depende do que for melhor"): **várias**. Fontes do dono: `docs/STUDIO_MODE_TIMELINE.md` (timeline, palco, pedaços, keyframes, efeitos) e `docs/MODO_STUDIO_E_MOTOR_HIBRIDO.md` (ossos, câmara 3D,
céu, deteção). Ele próprio diz que a ideia não está bem estruturada. O que se segue arruma as duas; ele **concordou** em 28/12/2026, incluindo com o que está em "Onde se afasta".

## A regra que arruma tudo
**No Desenho desenha-se; no Studio dá-se vida ao que já está desenhado, sem redesenhar.** O Studio tem três partes, na mesma timeline:

| Parte | O que faz |
|---|---|
| Montagem | faixas e pedaços: cenas, vídeo, imagens, texto, som; grupos; efeitos |
| Personagem | ossos sobre o desenho frame a frame, dobrar braços e pernas, malha |
| Palco | câmara com profundidade, cenário, céu de dia e de noite, grade |

## Palavras dos documentos e o que são aqui
Flipbook = animação (`pdoc::Doc`). Clip = pedaço (`film::Piece`). Track = faixa (`film::Lane`). Stage = a folha do filme. Easing = ritmo. Compose = `Piece::base`.
Perform = gravar o gesto.

## O que já há e o que falta
| Pedido | Estado |
|---|---|
| Desenho frame a frame, fantasmas, frames que duram, camadas | feito (Desenho) |
| Keyframes, ritmo, primeiro ponto automático, caminho à vista | feito para camadas e câmara; o motor serve o Studio |
| Som: forma de onda, cortar, aparar, volume, acertar a imagem por ele | feito (Desenho) |
| Gravação automática, recuperação, desfazer | feito; falta estender ao filme |
| Várias animações no projeto, ecrã do Studio com animações, imagens e som: aparar, cortar, duplicar, mover, transparência, volume | feito, por ver no telemóvel |
| Velocidade de um pedaço | motor feito, sem botão |
| Movimento nos pedaços, exportar o filme | feito, por ver no telemóvel |
| Vídeo na timeline, com o som dele, que se pode separar | feito, falta ver no telemóvel |
| Grupos, escolher vários, texto, passagens | feito: `studio_text.hpp`, `film::Joint`; o painel do aspeto e o das passagens ficam no lugar da fita, para não taparem o filme |
| Gravar o gesto num pedaço; câmara em tempo real no Desenho | feito, falta ver no telemóvel |
| Modos de mistura, máscaras, filtros (desfoque, nitidez, ruído, cor) | por fazer |
| Ossos, dobrar membros, malha | contas feitas e com testes (`studio_rig`, `studio_skin`, `studio_mesh`), por ligar |
| Câmara com profundidade | feita, falta ver no telemóvel |
| Céu, grade | por fazer |

## Onde se afasta dos documentos, e porquê
- **Sem os modos Compose, Perform e Keyframe.** Três modos são três sítios onde alguém se perde. Escolher um pedaço e arrastar arruma-o; o botão
  Movimento marca keyframes; dentro dele, um botão vermelho grava o gesto enquanto o filme corre.
- **Sem as etiquetas Tradicional, Com ossos e Híbrido**, nem o limite dos 85 %: qualquer camada pode ter ossos e um desenho novo em qualquer frame. Um sinal
  de osso na camada chega. O resultado que o documento quer (misturar sem escolher modo) fica garantido por construção.
- **Faixa principal que encosta sozinha** (CapCut, pedido do dono), e faixas livres por cima (os documentos).
- **Tempo em amostras de som** e não em frames inteiros: acerta com o som e com vídeos de outros fps. O que se faz com o dedo agarra-se sempre a um frame.
- **Tudo em C++**; as partes em Kotlin não se aplicam. Os três dedos ficam para refazer, que já é a regra da app.
- Fora do Studio, noutra lista: entrar com Google, primeiros passos, zoom até 800 %, pincéis por QR.

## Para quê
Montar o filme inteiro (cenas desenhadas, vídeo, imagens, som, texto) e corrigir uma cena sem exportar nem voltar a importar.

## O que se vê
- Um projeto, duas vistas. O botão da claquete troca entre **Desenho** (o que há hoje) e **Studio**.
- Em cima o filme; em baixo a timeline: agulha parada ao centro, a fita corre por baixo dela, dois dedos esticam o tempo.
- Botões de baixo conforme o pedaço escolhido: cortar, duplicar, velocidade, movimento, volume, apagar.
- Com uma animação escolhida, o pincel abre-a no Desenho; ao voltar, o Studio já mostra a mudança.

## As peças
- **Animação**: camadas, som e câmara próprios (`pdoc::Animation`). A folha e os fps são do projeto.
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
Os ids de camadas e desenhos já são únicos no projeto. Cada animação tem os seus registos `Frames` e `Extra` com chave própria; a primeira fica na
chave de sempre. Um projeto antigo é um projeto com uma animação, e grava-se igual enquanto não se usar o Studio. O filme é um registo `Extra`.

## Velocidade (Redmi A5)
- Só se pinta o que está debaixo da agulha; as animações usam as texturas que o Desenho já guarda.
- Vídeo: o descodificador do telemóvel, diretamente para uma textura; sem cópia pequena, a menos que o telemóvel mostre que faz falta. Quantos vídeos aguenta ao mesmo
  tempo **mede-se no telemóvel** antes de prometer.
- Ao exportar volta-se sempre ao original.

## Ordem
Cada passo compila, tem testes e deixa o Desenho a funcionar como estava. Os testes `TL-xxx` são os do documento da timeline.
1. Motor da timeline (`studio_film.hpp`). **Feito.** TL-002 a TL-006, no motor.
2. Várias animações no mesmo ficheiro e o filme gravado. **Feito.** TL-001, TL-016, TL-018.
3. O ecrã: ver, correr a fita, escolher, cortar, aparar, mover, desfazer; animações, imagens e som. **Feito**, por ver no telemóvel. TL-015, TL-017.
4. Movimento nos pedaços, e exportar o filme. **Feito**, por ver no telemóvel. TL-007 a TL-009.
5. Vídeo na timeline, com o som dele, que se pode separar. **Feito**, por ver no telemóvel. TL-013.
6. Texto, transições, grupos, escolher vários. TL-011.
7. Personagem: ossos, dobrar membros, malha.
8. Palco: câmara com profundidade (feita), céu, grade.
9. ✔ Gravar o gesto. Modos de mistura, máscaras, filtros. TL-010.

## Gravar o gesto: o que se aprendeu com o Procreate Dreams
Pedido do dono em 28/12/2026. A app só existe para iPad e iPhone, não se pôde experimentar; isto vem do manual oficial, lido por resumos de pesquisa.
- **Lá:** põe-se a agulha, liga-se Perform (a agulha vira sinal de gravar) e arrasta-se em qualquer sítio do palco. Levantar o dedo faz pausa, voltar a arrastar
  continua. Mexer no cursor de um filtro (transparência, desfoque) também grava. Há um acerto "Motion filtering" (0 % = tal e qual, mais = mais suave).
  O gravado fica em keyframes por baixo do pedaço; gravar outra vez o mesmo tipo de ação substitui o anterior.
- **Queixas que resolvemos:** funções escondidas, e o movimento que não sai como foi feito por causa da suavização.
- **Aqui:** um botão vermelho dentro de Movimento (sem um modo à parte). O filme só corre enquanto o dedo mexe, e o que se vê a gravar é o que fica.
  Move, aumenta, roda e muda a transparência. No fim o gesto reduz-se a poucos keyframes, com um erro que não se vê, para se poderem corrigir à mão;
  um cursor Suavizar mostra logo o resultado. Cada gravação é um passo de desfazer e só troca o troço por onde passou.
- **Da timeline dele, para o passo dos grupos:** beliscar depressa mostra o filme todo; rodear pedaços ou keyframes para escolher vários;
  o ritmo escolhe-se segurando entre dois keyframes. Os três dedos não: aqui são refazer.

## Caminhos considerados
1. Várias animações num projeto: permite um filme inteiro. **Escolhido.**
2. Uma animação por projeto e o Studio à volta dela: mais simples, mas um filme com cenas obrigaria a exportar e importar.
3. Faixas de vídeo dentro do Desenho: mistura frames com segundos e enche a área de desenho. Posto de parte.
