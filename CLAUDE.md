# Animation Studio: passagem de trabalho

App Android de animação 2D (quadro a quadro e com ossos) para animadores sem computador. A meta do dono: ser a
primeira ou a segunda melhor app de animação no telemóvel, ao nível de Toon Boom Harmony / Blender no que faz, com a rapidez
do RoughAnimator. Fala com o dono em português.

**Onde ficámos, o que o dono decidiu e o que falta: `docs/ESTADO.md`.** Lê-se ao começar e atualiza-se ao acabar (skill `continuar`).

## Regras do dono (não negociáveis)

- A app é 100% C++ (NativeActivity). Zero Kotlin/Java. Não propor híbridos nem pontes. **Única exceção, escolhida pelo dono a 01/01/2027:** `src/main/folha/Folha.java`, só para a folha das contas do Google (o Android só a dá a um objeto Java). Não lhe juntar mais nada.
- Sem remendos. Se algo está lento ou mal feito, refaz-se bem. Sem truques de qualidade no zoom: nada de imagem esticada,
  nada de textura diferente enquanto desenha e depois de largar.
- O traço ao vivo é igual ao traço largado. O balde nunca vaza, mesmo com traço 0,3.
- A interface e a qualidade do traço são as que ele desenhou. Não poluir a área de desenho.
- Desfazer com 2 dedos, refazer com 3. Camadas independentes. Um único menu ⋮.
- Módulos com testes próprios.
- Ser honesto sobre o que foi testado: nada está testado no telemóvel até ele dizer.
- Nunca pedir nem guardar a palavra-passe ou o base64 da keystore.

## Onde está tudo

- Código: `app/src/main/cpp/` (os testes em `app/src/main/cpp/tests/`). Não pôr código na raiz.
- Ramo de trabalho: `claude4-cpp`. O ramo `claude3.1-ui2` é o Kotlin antigo, congelado: nunca fazer merge.
- CI: `.github/workflows/android-debug-apk.yml` compila qualquer ramo a cada push (um push novo cancela o anterior). Ao
  arrancar, a app mostra "Versão C++ <sha>". O dono instala o APK por cima do que tem e diz "verde" quando o CI passa.
- Testes no computador: a tarefa `testNativeCpp` em `app/build.gradle.kts` tem a lista. Cada um compila sozinho, a partir de
  `app/src/main/cpp`: `g++ -std=c++17 -O1 -Wall -Wextra -pthread -I. -Itests tests/studio_<nome>_test.cpp -o /tmp/t && /tmp/t`
  Testes de carga (o dono: "testes intensos para a app não travar"): `studio_monkey_test` faz gestos ao acaso em toda a app e reprova se uma imagem demorar demais (com `LENTO=1` e `-fsanitize=address,undefined`
  apanha o que a fecharia); `studio_paint_test` pinta com todos os pincéis e tamanhos (`TUDO=1`: meia hora). Na CI corre a volta curta. Mexer em estado partilhado ou em memória = correr o do acaso a sério.
  Na CI os testes correm três de cada vez (cabe tudo no limite de 60 min, com o AAB); o que falha volta a correr sozinho e só conta se falhar assim, porque muitos medem o tempo.

## Telemóvel de teste

Redmi A5, Mali-G57 (um só núcleo gráfico), OpenGL ES 3.2, MSAA 16x, ecrã 1640×720. minSdk 28, NDK 27.2.
Depois de um zoom com dois dedos aparece um aviso temporário (`studio_meter.hpp`):
`Zoom X fps · pior Y ms · CPU a · GPU b ms · N toques/s · ... lisos, pincel, balde`.

## Como se desenha (GPU)

- `studio_ink.hpp`: `ink::spine` resolve o traço (linha central, raio, normal). `ink::outline` faz dele os polígonos da CPU
  (exportação, miniaturas, testes).
- `studio_glmesh.hpp`: da mesma espinha sai a malha da GPU: faixa de quadriláteros, leques nas voltas e círculos nas pontas,
  tudo virado para o mesmo lado. O resultado é a união das peças.
- `studio_glstroke.hpp`: uma passagem por traço; o stencil guarda uma marca por traço para cada amostra pintar uma só vez.
  Não voltar a contar voltas no stencil (8 bits dá a volta aos 256 e fazia um fio branco em traços grossos) nem a pintar a
  caixa à volta do traço (custava vários ecrãs por imagem).
- A malha é uma só para todos os zooms (`kMeshScale = 8`): o zoom muda só a matriz.
- Zoom: cada imagem volta a desenhar os traços (nunca se estica uma imagem pronta), por isso só se faz conta onde ela muda alguma
  coisa. `studio_blocks.hpp` parte a folha em quadradinhos (`studio_glblocks.hpp` pinta-os): no balde, o meio é cor lisa e só a
  borda se calcula; num pincel de toques, só os quadradinhos por onde passou; da interface, só os que têm alguma coisa.
- Desenho com balde: a tinta fica à parte (`inkGroup`) e um balde novo só pinta a cor por baixo dela; a tinta que se juntou depois acrescenta-se. Um atalho novo
  tem de dar a mesma imagem que o caminho comprido (`Renderer::shortcuts = false`): o teste da GPU compara-os em vários zooms.
- Miniaturas dos frames (`studio_thumbs.hpp`): pintam-se noutro fio; a interface mostra a anterior até a nova estar pronta. Nada que
  cresça com o número de traços pode correr no fio principal depois de um traço.
- O balde pinta-se na GPU (`studio_gpu.hpp`). Só carimbos antigos e borracha de cerdas se calculam na CPU a cada
  mudança de vista.
- Imagens (`studio_glimage.hpp`): enviam-se uma vez para a placa e o zoom, a rotação e a perspetiva são só a matriz.
- `studio_gldabs.hpp`: pincéis de toques (lápis, tintas, luz, nuvem, fogo). A cobertura acumula-se num canal de uma página e
  depois recebe papel, cor e tom. As contas são as de `studio_dabs.hpp`: mudar uma obriga a mudar a outra.
- Traço em curso (`liveDabs` e `liveShapes` em `studio_gpu.hpp`): os toques que já não mudam ficam acumulados na página `kKept` e em
  cada imagem só se pinta a ponta; nas formas (erva, folhas) refaz-se só o retângulo onde caiu uma nova. O teste da GPU percorre a
  biblioteca toda e exige zero píxeis de diferença para o traço pintado de uma vez. Um toque já dado não pode depender do
  comprimento do traço, senão recomeça tudo. No alvo com várias amostras não limitar com o scissor: usar o modo 3 de `quad`.
- A tinta de cada desenho cresce na placa sem se reenviar (`studio_glgrow.hpp`, `gl::Growing`: só se acrescenta no fim) e não fica cópia dela na memória da app. Todos os
  desenhos juntos têm um limite (`kInkBudget`, 160 MB): o que há mais tempo não se vê sai, e volta a fazer-se quando se vir.
- A caneta atual é `caneta-b` (escolhida pelo dono). Traços antigos mantêm o aspeto.

## Pincéis

- `studio_library.hpp`: a biblioteca (nome, categoria, receita). Um pincel novo é uma linha com um `make::`. Os ids gravam-se nos
  projetos: depois de publicados não mudam. Na app só aparece o nome do pincel, nunca de onde veio. Nada de imagens: tudo é
  calculado.
- `studio_tip.hpp`: como a ponta anda no traço e os caminhos com física: raio (`FORKED`), nuvem (`BILLOW`), fogo (`FLAMES`), lua (`MOON`),
  névoa em fios (`SILK`).
- `studio_shapes.hpp`: formas em polígonos convexos. Cada forma desenha-se uma vez (`mould`) e depois só se pousa.
- `studio_tone.hpp`: a cor dentro do traço. `VOLUME`: sombra e luz a partir da cor escolhida (raiz escura, ponta clara). `FIRE` e
  `CEL`: a cor sai da densidade do gás. As peças com sombra vão para a GPU da frente para trás e a marca do stencil deixa ficar a
  primeira; as mesmas contas estão nos shaders.
- `studio_face.hpp`: o que uma ponta traz desenhado, calculado ao abrir a app num fio à parte: a Lua (mares e crateras nos sítios
  verdadeiros; a cor muda, o desenho não: `tone::STONE`) e os fios da névoa (`tip::SILK`).
- Nuvem: aerógrafo (densidade) com a beira comida por ruído, como pastel (`dabs::detail::fleece`). O dono não quer bolinhas nem
  desenhos de nuvem ou de fogo: quer a física (luz, sombra, calor). As imagens que ele manda são para estudar, nunca para copiar.
- Biblioteca na app: tocar no pincel já escolhido abre o tamanho; o botão com o nome abre a biblioteca, ao centro, com Todos,
  Recentes, Personalizados e pesquisa. O dono achou grande o painel maior do que este: não aumentar.
- `studio_snap.hpp`: desenhar e segurar (550 ms parado) vira reta, arco, círculo, elipse, triângulo, quadrilátero ou retângulo;
  arrastar sem levantar ajusta. Só com a caneta, e não nos pincéis com física. Um rabisco ou uma letra ficam como estão.
- `studio_brushlist.hpp`: pesquisa sem acentos, usados há pouco e guardados (pincel com tamanho e opacidade), gravados em
  `pinceis.txt`.
- Teste da GPU no computador (não está no Gradle porque precisa de EGL), a partir de `app/src/main/cpp`:
  `g++ -std=c++17 -O1 -pthread -I. -Itests tests/studio_gpu_test.cpp -lEGL -lGLESv2 -o /tmp/g && EGL_PLATFORM=surfaceless /tmp/g`

## Balde (`studio_fill.hpp`, `studio_fillaa.hpp`, `studio_dfill.hpp`)

- Lê três coisas **separadas** (`Ground`): a tinta, o eixo de cada traço e o que está pintado por baixo. Nunca as juntar numa imagem só: a zona vizinha já pintada passava
  por linha e a cor nova entrava 24 píxeis por ela dentro (era o defeito até 28/12/2026).
- Debaixo de uma linha cada região vai até ao **eixo** e nunca o passa, seja qual for a espessura ou o pincel. Papel dentro de um traço com textura é grão, não região (`body`).
- Frestas: só se a cor chegar à beira da folha. Primeiro pelas pontas dos traços (`joinEnds`, até 24), depois pelo fecho morfológico.
- Repintar com cor cheia tira o balde de baixo (`buried`). Tocar em tinta cheia muda a cor do traço (`dye`); a até 4 píxeis da beira conta a região ao lado.
- Ler a folha é pintar todos os traços: o `dfill::Memory` guarda-a entre dois toques e só junta o que há de novo; com o balde na mão, o `Session::tick` adianta-o aos bocadinhos
  (`pouring`). Tem de dar sempre o mesmo que ler do princípio (`remember`, no teste).
- `studio_bucket_test`: espessuras 0,3 a 60, a biblioteca toda, cores, repintar, frestas e 96 folhas de linhas ao acaso com cada zona de sua cor. Mexer no balde = passar neste.

## Camadas

- Lista (`studio_ui.hpp`): deslizar rola; segurar 420 ms ou puxar a pega (seis pontos) levanta a camada, a lista abre até 5 linhas e
  largar move-a; tocar na camada já escolhida abre o menu (nome, esconder, opacidade, duplicar, duplicar vazia, apagar).
- "Duplicar vazia" copia só os tempos e fica por baixo, para pintar debaixo da linha.
- A camada ativa segue o id, não a posição, também em desfazer. A opacidade só conta como um passo quando se larga
  (`previewOpacity`, `endOpacity`). Numa camada escondida não se desenha: aparece um aviso.
- Mudar a estrutura não copia desenhos (`Editor::discard` só guarda os apagados): manter assim, senão engasga em projetos grandes.
- Desenho e plano: `docs/superpowers/`.

### Efeitos da camada (`studio_style.hpp`, `studio_glstyle.hpp`)

Tocar na camada → "Efeitos": Modo de mistura (11), Bloquear Alpha, Máscara de corte, Efeito pixel, Efeito de Brilho. Os nomes ficam escritos.

- As contas estão em `style::` (CPU) e as mesmas em `gl::Styles` (GPU); `studio_gpu_test` compara as duas. Uma camada normal não passa por aqui: não custa nada nem muda um píxel. No ficheiro só se escreve o bloco "LOOK" de camadas com efeitos.
- Bloquear Alpha: os traços e o balde só pintam onde já há tinta (`mode = 1`); a borracha recusa e diz porquê.
- Máscara de corte: prende-se à primeira camada de baixo que não esteja também presa; se essa está escondida, esconde-se. Um desenho não se prende ao cenário; a de baixo de todas ignora.
- Efeito pixel: pinta-se em pequeno (média de 4x4 na GPU) e mostra-se aumentado, por isso é nítido em qualquer zoom.
- Brilho: tamanho em píxeis da folha, igual com qualquer zoom, mesmo quando o traço que brilha está fora do ecrã. Guarda-se
  (`Renderer::lightFor`) e só se refaz quando o desenho ou a vista mudam; antes refazia-se em cada imagem e a app travava.

## O tempo das camadas e vários frames

- **`Doc::localOf(camada, t)` e `Doc::drawingAt` (`studio_pdoc.hpp`) são o único sítio que diz o que uma camada mostra no frame `t`.** O ecrã, a reprodução, as capas,
  a casca e a exportação perguntam-lhe. Nunca indexar `Layer::frames` com o frame da animação: é o frame *da camada* (`Session::localFrame`).
- **As camadas são independentes por defeito e nenhuma espera por outra** (regra do dono): mexer no tempo ou nos frames de uma nunca muda as restantes. Não há opção
  para isso no menu. Uma camada nova traz sempre **um só frame, vazio**.
- Normal: começa no frame 1. Loop (um interruptor no menu da camada): o ciclo repete-se desde o frame 1, até ao fim ou um número certo de vezes; acabadas, a camada
  não mostra nada. Livre: começa em `Layer::start`; é só dos vídeos importados, para acertarem com o som deles. O cenário começa sempre no 1 e só tem o "Manter".
- Desenhar numa repetição muda o frame do ciclo. Fora do tempo da camada não se desenha: um aviso diz onde começa ou acaba (`Session::refusal`).
- **"Manter"** (`Layer::keep`, um interruptor por camada; pedido do dono, a partir de um vídeo em que uma palavra se vai apagando de frame em frame): cada frame novo começa com o
  desenho do anterior, e desenhar ou apagar num frame onde um desenho ainda dura faz lá uma cópia, que vale daí para a frente (`Editor::continueFrame`). **Os frames de trás nunca mudam**:
  não é um desenho partilhado por todos. A cópia e o que se fez nela são um só passo de desfazer; um traço cancelado não deixa cópia (`Session::closeStep`). Ligar ou desligar não mexe no que
  já existe. A cópia herda a geometria e a pintura do original (`gpu::Renderer::inherit`): começar um traço num desenho cheio não o volta a pintar. No ficheiro é o bloco opcional `KEEP`.
- No ficheiro é um bloco opcional (`TIME`) no fim do registo da camada: uma camada normal grava-se byte a byte como antes.
- **Painel dos frames, como no Kotlin antigo** (pedido do dono; não voltar a um menu de ícones junto à escolha): tocar no frame atual abre-o, **ao meio do ecrã, em botões soltos, sem painel nem título**. Colar e Novo à
  esquerda, Copiar, Vários, Duplicar, Apagar, Novo e Colar à direita (`Ui::frameAct`). O que se copia cola-se também noutra camada (`Session::keepFrames`).
- **Mover frames, como no Kotlin antigo** (pedido do dono; `studio_frames.hpp`): segurar num frame levanta-o e arrasta-se para qualquer lugar, **também noutra camada** (a lista abre-se).
  A marca vermelha diz onde cai: cheia, os que lá estão chegam-se para o lado; só moldura, fica nesse lugar. Um desenho que dura vários frames vai inteiro.
  Para outra camada, fica um lugar em branco donde saiu, para o resto não mudar de tempo, e nunca se tapa um desenho (`Editor::dropFrames`).
- Vários frames: só por "Vários", no painel, e depois arrastar por cima deles. Arrastar os escolhidos deixa uma **cópia**, que fica **no lugar** do que lá está (como no Kotlin); segurar
  neles e arrastar leva-os a eles; as duas coisas também para outra camada. Tocar neles abre o painel, que vale para todos; tocar fora larga-os. Um passo de desfazer cada. Só frames verdadeiros (`Pick::real`): nem repetições nem o que vem depois do último.
- O dono quer os menus baixos: o da camada (`kPropsTall`) e o dos frames não devem crescer em altura.
- Testes: `studio_timing_test` e `studio_frames_test`.

## Cor

- `studio_colors.hpp`: contas (matiz, saturação, brilho), paletas prontas, cores usadas há pouco e guardadas (`cores.txt`, com a cor atual).
- Painel (`studio_ui.hpp`): tocar na amostra abre, ao centro, Roda, Harmonia, HSB, RGB e Paletas; arrastar a amostra para uma zona fechada pinta-a.
- Harmonia (pedido do dono, visto no FlipaClip; é a que abre primeiro): disco cheio de matiz e saturação, a cor oposta marcada numa bola pequena que se toca para
  a escolher, e a faixa do brilho. Com uma cor quase preta o disco não apaga, e tocar nele acende a cor.
- O dedo fica preso à parte onde começou (anel ou quadrado). O cinzento e o preto não esquecem a matiz (`hsv_`).
- As usadas há pouco só mudam quando o painel fecha (`endPick`), para não encherem enquanto se arrasta.

## Laço

- **O laço nunca reduz a qualidade**: não copia píxeis nem muda pontos. Cada traço (ou tinta do balde, ou imagem) guarda o original
  intacto e um lugar (`pdoc::Stroke::place`: mover, rodar, aumentar, espelhar). Pinta-se sempre do original com vista∘lugar, e a textura vai com o
  traço. Nunca "aplicar" o lugar aos pontos. O teste mexe 120 vezes, volta ao sítio e exige a mesma imagem.
- **Corta exatamente pelo risco.** Um traço que a linha atravessa parte-se em dois, na primeira vez que se mexe: o mesmo traço inteiro duas
  vezes, cada um com o seu recorte (`pdoc::Cut`, em `Stroke::cuts`), o contrário um do outro. Nunca partir os pontos nem recortar uma
  imagem: o recorte calcula-se da forma em cada zoom. `studio_cut.hpp` (contas e CPU), `studio_glcut.hpp` (GPU: marca `kHidden` no stencil
  antes de pintar; traços seguidos com o mesmo recorte partilham-na). Na GPU, partir sem mexer dá a mesma imagem, amostra a amostra.
- **Só se corta onde a pessoa riscou.** Um risco que não fecha não se fecha com uma reta: `closedAround` leva o fecho à volta da tinta de cada
  traço. As pontas de quem passa do ponto de partida não contam (`withoutTails`).
- `studio_dlasso.hpp`: escolher olha para a tinta que se vê (`look`), não para os pontos. Somar, tirar (`Join`) e "inteiros" existem no
  motor mas não na interface: o dono mandou tirá-los, com Duplicar, Espelhar, Copiar e Apagar.
- Interface do laço, pelo modelo do Kotlin antigo (`SelectionPanel.kt`). Botões (só ícones): Laço, Retângulo, Copiar, Colar, Selec. tudo, Selec. nada
  e Perspetiva. Sem elipse. As pegas a meio dos lados da caixa esticam e comprimem (não têm botão, por pedido do dono). Risco
  tracejado e fino (não quer fio liso), e **uma marca de cada vez**: o risco enquanto se desenha, a caixa depois de largar.
- Esticar e perspetiva: `Xform::bend` (`studio_xform.hpp`), uma projeção por cima do lugar, gravada num bloco à parte (`BEND`). `scale`,
  `angle` e `linear` não a contam: quem pinta desenha direito e só no fim leva cada ponto ao sítio. Na GPU todos os shaders passam por
  `bentAt` (vértices) ou `flatAt` (contas por píxel), em `studio_glstroke.hpp`: um shader novo também tem de passar. Na CPU os contornos vão por
  pontos e o resto por `dpaint::prepareBent`. A espessura muda ao longo do traço: usar `pdoc::widthAt`.
- Quem lê os pontos de um traço (balde, borracha de traços, toque) tem de usar `cut::pieces`: o que está escondido não conta.
- Na CPU, num píxel cortado a meio onde há linha por cima de tinta, a mistura não é exata (1 píxel de borda); na GPU é.
- Borrachas: o que está apagado fica apagado. Um traço com borrachas por cima vai com cópias delas num conjunto (`Stroke::set`), que se
  pinta à parte; por isso passa para cima da última borracha solta.
- `studio_pick.hpp`: a caixa, as pegas e o que o dedo faz com elas. O alvo a meio é o ponto à volta do qual roda
  (`Frame::hinge`): arrasta-se, não muda o desenho, e perto do meio volta ao meio. `studio_marks.hpp` / `studio_glmarks.hpp`: desenham-nas (CPU / GPU).
- Enquanto o dedo mexe, o documento não muda (`Session::lifted`); a GPU pinta uma vez o que está quieto (`Renderer::Hold`) e, em cada
  imagem, só o que se mexe. Ao largar não se repinta nada. Tudo o que se faz num gesto é um passo de desfazer, e a caixa volta com ele.
- A GPU reaproveita a geometria dos traços pelo `uid`: desfazer não recalcula nada.

### Tutoriais (`studio_lessons.hpp`, `studio_learn.hpp`)
As lições (uma por ferramenta, todas) estão em `studio_lessons.hpp`; o cartão e quem as conduz em `studio_learn.hpp`. Na primeira vez que a app se abre começa logo a
primeira (`Desk::welcome`, marca `bemvindo.txt`): quem sai cai nos projetos, quem acaba segue para a seguinte. Depois ficam no capelo na lista dos projetos → lista das lições. Cada uma abre uma folha de treino (`treinos/`, fora dos projetos, apagada no fim pelo fio das cópias, `Keeper::discard`) na app
verdadeira. Um passo = uma frase + o botão marcado (`Spot`) + o gesto do dedo animado (`Show`) + a condição para avançar (`done`, compara
`Now` de agora com o do início do passo). O cartão escolhe o sítio onde menos tapa e nunca fica em cima do botão nem do caminho do dedo.
`Now::pressed` conta os toques no botão marcado (`detail::did`), para o que não muda nada que se possa medir. As folhas de treino (`Paper`) já trazem o que a lição precisa: bola a andar,
música feita na hora, Studio aberto, cenário 3D. Nada se bloqueia. Tudo o que é da pessoa (`Ui::Habits`: pincel, cores, listas, lados do ecrã…) volta no fim (`Ui::unteach`), e a
meio guarda-se o dela e não o do treino (`Ui::owned`): preferência nova que uma lição possa mudar = campo novo em `Habits`. `studio_learn_test` faz todas as lições seguindo só
o que o ecrã mostra: ao mudar um botão ou um fluxo, a lição correspondente tem de continuar a cumprir-se; ferramenta nova = lição nova.

### Línguas (`studio_lang.hpp`, `studio_words.hpp`)
Português, inglês e espanhol. A do telemóvel (outra qualquer: inglês), ou a escolhida nas definições (globo). O texto no código é o português
dentro de `tr("…")`; as listas de nomes ficam em português e passam por `tr()` ao desenhar. Frases com números ou nomes: uma frase só, com `%`
(`lang::with`), nunca aos bocados. O que a pessoa escreveu nunca se traduz. `studio_lang_test` lê o código e falha se faltar uma tradução:
texto novo = linha nova em `studio_words.hpp`. Uma língua nova é mais uma coluna, e um código e um nome em `studio_lang.hpp`.

### Varinha mágica (`studio_wand.hpp`)

- Terceiro botão do laço. Marca uma **área** (`wand::Area`): a mancha da cor onde se toca, ou o espaço vazio fechado por linhas (com as
  paredes do balde: não passa por frestas). Tocar noutro sítio junta; tocar dentro da área tira; tocar fora da folha larga tudo. A
  semelhança muda-se a arrastar o toque ou na régua ao lado dos botões, que refaz o último toque. Só olha para a camada ativa.
- A área fica marcada com qualquer ferramenta e em qualquer camada, naquele frame: pincel, borracha e balde só pintam lá dentro (o traço
  leva-a como recorte, `Stroke::cuts`; ao vivo já se vê cortado). Botões: encher, apagar, inverter, copiar, perspetiva, virar (horizontal e vertical), largar.
- `Area::seen` é onde se pinta e apaga; `Area::under` entra por baixo das linhas à volta, para encher sem fio de papel.
- Escolhe traços, não píxeis: sabe-se quem faz cada píxel (`wand::Sheet`). O que está todo na mancha vai inteiro, sem corte nem halo; um
  pincel de várias cores ou falhado conta como um só; o que está tapado por baixo de outra cor fica. Só se corta um traço que tenha partes à
  vista fora da mancha, com o mesmo `pdoc::Region` do laço.
- `wand::Field` guarda com que semelhança cada píxel entra: arrastar só compara, não volta a procurar.

### Conta-gotas (`studio_dropper.hpp`)

- Dedo parado 2 segundos na folha, com qualquer ferramenta: abre a lupa e a cor debaixo do dedo passa a ser a do pincel; arrastar muda-a,
  largar fica, outro dedo desiste. O que estava a meio larga-se sem deixar marca. Lê a folha como ela sai, sem sombras nem guias.

## Projetos

- `studio_desk.hpp` junta tudo: a lista (`studio_home.hpp`), a estante no disco (`studio_shelf.hpp`), a sessão, as capas
  (`studio_cover.hpp`). O teste `studio_desk_test` percorre-a como quem usa a app; com `<letras.ttf> <pasta>` guarda imagens dos ecrãs.
- Cada projeto é uma pasta: `projetos/<id>/projeto.studio`, com `.info` (a ficha para a lista), `.copia` (o espelho) e `capa.img`.
  Apagar muda para os apagados durante 30 dias.
- Pastas (um só nível): o ícone no canto superior esquerdo cria uma. Um projeto entra segurando nele (levanta-se; o menu só vem se se largar sem o mexer) e arrastando-o para a pasta (em cima de outro projeto
  faz-se uma pasta com os dois; dentro dela, largar na barra de cima tira-o) ou por ⋮, Mudar de pasta. O que se cria ou importa com uma pasta aberta fica
  nela. Apagar uma pasta nunca apaga projetos. No disco: `pastas/<id>` (o nome) e `projetos/<id>/pasta` (em que pasta está).
- Grava-se sozinho 0,7 s depois de a mão parar (sem esperar pelo disco) e, ao sair ou ir para trás, com tudo confirmado no disco.
  Se não houver espaço, avisa e não sai do projeto.
- O ficheiro só cresce: cada gravação acrescenta e fecha com uma marca; um corte de energia perde, no máximo, a última. `studio_safety.hpp`
  mantém a cópia noutro fio. `studio_rescue.hpp` junta o que está são no ficheiro e na cópia, escreve um novo, confirma-o, e guarda o
  estragado ao lado (`.danificado-<hora>`). Abrir recupera sozinho e diz o que aconteceu.
- **Espaço no telemóvel** (o dono: 1,43 GB com um modelo e um ou dois vídeos): o que se tira de um projeto sai mesmo do disco. Ao fechar, `Keeper::slim` reescreve o ficheiro só com o que se usa, se o resto pesar;
  `sweep`/`tidy` tiram cópias e restos; `Reel::leave` apaga os vídeos que já ninguém usa; `clip::twin` não deixa o mesmo vídeo entrar duas vezes. Cada projeto diz quanto pesa (`shelf::weight`) e os Apagados têm "Esvaziar". `studio_space_test`.
- `studio_painter.hpp`: a pintura partilhada pelos dois ecrãs.

## Teclado

É sempre o do telemóvel (regra do dono): nunca desenhar um nosso. `studio_keyboard.hpp` cria por JNI, no fio da interface, um campo
de texto do sistema com um píxel; lê-o e entrega o texto ao `typing::Field` aberto, que a app desenha **em cima**, porque o teclado tapa
a metade de baixo. A entrada da app é `studio_onCreate` (manifesto), para apanhar o Looper desse fio. Não há teste no computador disto.

## Importação (em curso)

- Importa-se pelo menu do botão do painel lateral (`Popup::Main`, como no Kotlin antigo: importar, exportar, arrumação, voltar aos projetos). O ⋮ é
  só das camadas. **A galeria é a do próprio telemóvel, por cima da app, sem sair dela** (pedido do dono; não voltar a um painel nosso).
- Uma NativeActivity não recebe a resposta da galeria (`onActivityResult` só existe em Java). `Gallery::launch` abre-a (`PICK_IMAGES`, Android 13+) e, quando
  a app volta (`uncovered`), `look` pergunta ao Android a que imagens a app ficou com acesso que se possa guardar: são as escolhidas. Antes de abrir tira-se
  esse sinal às anteriores (`revokeUriPermission`, só à nossa app). Lido no código do Android 13 a 15, **falta ver no telemóvel**. Se não abrir, ou em
  Android mais antigo, usa-se o painel de `studio_album.hpp`. A ordem dos toques não se sabe: entram da mais antiga para a mais nova.
- Uma imagem entra no frame atual já agarrada pelo laço; várias entram uma por frame. Um vídeo importa-se sozinho.
- **Uma sequência é sempre um ZIP** (decisão do dono), uma imagem por frame pela ordem dos nomes ("2" antes de "10"). `studio_zip.hpp`.
- Um vídeo ou um ZIP é um `media::Reel`: mostra-se o que é (`Popup::Film`) e escolhe-se **Camada nova** (`Session::endFilm`: por baixo da
  atual, a partir do frame em que se está) ou **Projeto novo** (`Desk::make`: folha, velocidade e nome dele). Na lista de projetos vai logo
  para um projeto novo.
- Durante a importação o projeto não muda: entra tudo no fim, num só passo de desfazer e com uma só foto das camadas (`Editor::addFilm`,
  `insertFilm`). Parar deita tudo fora. O que chega vai-se pondo no disco (`Session::kStage`).
- `studio_video.hpp`: lê com o descodificador do telemóvel (AMediaExtractor, AMediaCodec, AImageReader); cada frame fica como JPEG no
  projeto, para andar nos frames ser imediato e o laço funcionar. Acima de 2560 reduz para metade. As cores e a rotação são nossas
  (`studio_yuv.hpp`, com teste).
- Receber um ZIP: o Android não deixa listar ficheiros que não são fotografias, vídeos nem sons, por isso chega por Partilhar ou Abrir com. O
  `activity-alias` Receber abre uma janela que só copia o ficheiro (`gallery::Receiver`), chama a app e fecha-se. `Only`, em
  `studio_android.cpp`, garante que a app nunca corre em duas janelas.
- `studio_media.hpp`: o que a interface vê (`Source`) e o fio que lê (`Loader`, no máximo 3 imagens à espera). `studio_gallery.hpp`: a parte
  Android, por JNI (lista do MediaStore, amostras, ficheiros, autorização). Esta, `studio_video.hpp` e a receção não têm teste no computador.
- `studio_photo.hpp`: abrir uma imagem, já direita (EXIF). Os formatos que não são PNG abre-os o telemóvel. Guarda-se sempre o ficheiro
  original, nunca se volta a comprimir (só os frames de um vídeo são novos).
- `studio_java.hpp`: as chamadas ao Android sem exceções a meio, em qualquer fio.
- `studio_intake.hpp`: as contas (formato, tamanho da folha, velocidade, que imagem do vídeo vai em cada frame).
- As imagens abrem-se noutro fio (`photo::Opener`): a GPU prepara as dos frames à volta (`Renderer::ahead`), volta a desenhar quando
  chegam (`wants`), e as miniaturas usam uma reduzida. Nunca abrir uma imagem no fio principal (`dpaint::Known`). Ainda o faz: o balde
  num desenho com imagem, o laço num PNG, e a capa ao sair.
- `studio_album.hpp`: escolher na galeria, dentro de um projeto e na lista deles. Na lista ("Importar") o que se escolhe vai sempre para
  um projeto novo: um vídeo, ou imagens uma por frame (`album::Picked`).
- O painel é pequeno por pedido do dono; durante a importação só se vê o cartão do progresso e a folha não muda de frame.

## Aspeto: uma só regra

O dono não quer "cara de app feito por IA". As medidas estão em `studio_painter.hpp` (`theme`) e valem para todos os painéis e para a lista de projetos:
- Cantos: `kPanel` (painel), `kKey` (tecla), `kCel` (frame, folha: quase reto). Teclas e painéis **sem contorno**: distinguem-se pelo tom.
- Escolhido é sempre claro (`kAccent`): uma tecla enche-se, um objeto (frame, camada, pincel, formato, projeto) leva um contorno. **Azul** (`kBlue`, um só) é da ação
  principal de cada painel, do que se arrasta e do que está ligado.
- Três letras: `kTitle`, `kText`, `kNote`. Nos painéis o texto fica à esquerda e os valores à direita; só o nome de um botão vai ao meio. Sem "·" a separar.
- Menus compridos vão por grupos, com uma linha; apagar um projeto fica à parte. **Todos os menus e painéis abrem ao centro do ecrã** (pedido do dono), menos o tamanho do pincel, que abre junto da ferramenta.
- Na lista de projetos só a capa tem caixa; por baixo, o nome e "12 frames, ontem".

## Definições: arrumação e cor da interface

A roda dentada no canto da lista dos projetos abre-as (`studio_settings.hpp`); **não estão no menu do projeto** (pedido do dono): o que é da app fica fora do projeto.
**Por grupos numa coluna à esquerda** (pedido do dono em 01/01/2027; `settings::Part`): **Conta** (entrar, criar conta, quem entrou, o plano, terminar sessão e, à parte, apagar a conta com uma pergunta que diz o que se perde e um botão que se segura 2 s), **Interface**, **Língua** e **Nuvem e cópias** (o lugar é de `cloud::Pane`, da sessão da nuvem, em `Settings::cloudBox`; título e voltar são daqui). Os ecrãs de entrar são os do `Counter` (`openAccount`), que volta sozinho à Conta ao entrar (`takeAccountDone`). Um grupo novo entra em `Part`, `kPartName` e `kPartIcon`. Aspeto a seguir por quem desenha um grupo: título `heading()` (22 dp) e nota por baixo, pílulas (`pill`, raio = metade da altura), largura `wide()` (até 460 dp), fundo `kCell`, ação principal `kBlue`, perigo `kDanger` à parte, por baixo de uma linha.
Uma pré-visualização (`studio_organize.hpp`) onde se arrastam os botões (trocam de lugar entre si, e a troca vê-se antes de largar; nenhum se perde; a cor também), a
timeline e as ferramentas; transparência dos painéis (10% de base, até 40%); cor. Vê-se logo, só fica com Confirmar, e sair é cancelar. `organize::slots` dá os
lugares ao ecrã e à pré-visualização: um botão novo entra em `Ui::kMovable` e em `ui::Tool` (a mesma ordem) e desenha-se em `ui::glyph` (`studio_glyphs.hpp`).
Cor (`studio_tones.hpp`): duas escolhas separadas (pedido do dono). **Cor da interface**: dez temas (Claro e Papel são **claros**, os outros escuros) e uma cor própria
(só a matiz; clara ou escura como o tema de onde se vem). **Cor de destaque** (`Tone::act`: ações, pegas e o que está escolhido): a da interface, seis prontas ou a própria. Muda a matiz e guarda a claridade, por isso a
letra lê-se sempre (o teste mede o contraste de todos). A letra é `kStrong`, `kInk`, `kSoft` (notas), `kDim`; `kDark` é o fundo de um campo e a letra em cima do que está escolhido.
`kWhite` e `kNight` não mudam: só em cima da cor de ação, da folha ou de uma miniatura. À volta da folha é neutro, claro nos temas claros (`Session::setOutside`). As cores que mudam são variáveis em `theme`: nunca as guardar numa constante nem escrever o número delas.
Guarda-se tudo em `interface.txt`.
O painel das ferramentas mede-se em `organize::kTool` e `kPanelW` (alargado a pedido do dono).
As células são `kTint` (branco muito leve por cima do painel), para a transparência passar.

Uma camada mais curta do que a animação segura o último frame. Na fita só os frames dela são células numeradas (as repetições de um loop ficam por dentro, não aparecem); o resto da linha é **um fundo seguido, sem divisões**: nem um buraco
(o dono tomou-o por um bug), nem células que parecem frames que não existem. Tocar ou desenhar lá funciona na mesma.

**Pincel e borracha** (como no Kotlin antigo, pedido do dono): um toque escolhe a ferramenta; na que já está escolhida abre a biblioteca, e segurar também; dois toques
seguidos abrem as configurações (tamanho com −/+, opacidade, suavização e corda, numa caixa baixa de duas colunas junto da ferramenta). A biblioteca abre logo ao primeiro
toque, sem esperar pelo segundo. Dali escolhe-se também desenhar Normal, Dentro ou Por trás. Do Kotlin falta o pixelado.

**Novo projeto** (`Home::drawNew`; o dono achou a anterior desorganizada): à esquerda a folha tal como vai ficar; à direita uma linha por escolha, alinhadas, com as opções numa só faixa. Uma escolha nova é uma linha
nova (`lineBox`), nunca caixas soltas.

**Folha** (`studio_field.hpp`): Simples, Com guias ou Animação, escolhida em Novo projeto. Na de animação a folha (`w`×`h`) é maior do que o quadro
(`fx fy fw fh`): desenha-se na folha toda, mas vídeo, capa e miniaturas são só o quadro (`field::onFrame`). As guias (quadro, zona segura, cruz, furos) são
marcas por cima (`Session::marks`), nunca desenho: não param o balde, ficam à vista ao reproduzir, e só vão para o vídeo se ao exportar se disser que sim. Menu, Guias mostra-as ou esconde-as em qualquer projeto.

**Definições avançadas** (`studio_tune.hpp`, `studio_tuning.hpp`): a tabela `tune::kFields` diz o que se pode afinar, entre que valores e em que pincéis (`brushspec::tunable`); o painel,
a gravação e a leitura saem dela. O número de cada campo fica nos projetos: **os novos entram no fim, nunca se trocam**. O painel só mostra o que mexe mesmo no pincel escolhido.
A afinação vai com o traço (bloco `TUNE` do desenho) e aplica-se só em `brushspec::make`, por isso ao vivo, largado, CPU, GPU e reaberto são o mesmo; nos valores de origem
o traço é igual, píxel a píxel, ao do pincel (há um teste que percorre a biblioteca toda). Cada pincel guarda a sua no ficheiro dos pincéis; Repor apaga-a.

**Ícones em vez de palavras** onde o desenho se percebe (pedido do dono): `studio_signs.hpp`. Segurar num ícone diz o nome dele (`Ui::nameOf`). O menu principal
tem ícone e uma palavra curta. **Os menus das camadas ficam só com os nomes escritos** (o dono não quer ícones aí).

## Movimento por keyframes

Um motor só (`studio_motion.hpp`) para as camadas, a câmara e os ossos. Pedido do dono: "bem feito e fácil de usar".
- Keyframes em frames **da animação** (não do desenho): um loop também atravessa o ecrã. Ficam em `Layer::move` e `Doc::camera`; um projeto sem eles grava-se igual.
- Uma camada vê-se por `vista.after(motion::xformAt(...))` em todo o lado: GPU (`Shown::view`), CPU (`DocRenderer::seen`), vídeo e capa. A
  opacidade é `Doc::opacityAt`. Desenhar numa camada que anda passa por `Session::lens()`; quem ler o dedo para desenhar usa `toLayer`, não `screenToSheet`.
- A câmara só se vê a reproduzir e no vídeo (`Session::through`); a desenhar vê-se a folha.
- Abre-se em Movimento, no menu da camada, e no botão da câmara. A barra (`studio_motionbar.hpp`) toma o lugar da timeline; arrastar na folha marca
  sozinho. Sem keyframes, o frame de onde se veio fica marcado também: muda-se de frame, arrasta-se, e já anda. Um passo de desfazer por gesto.
- O ponto de rodar só se leva depois de parar o dedo em cima dele: arrastar pelo meio do desenho tem de o mover.
- Na barra e na timeline não há espaços cinzentos (pedido do dono): um desenho que continua a ver-se mostra a miniatura em cada frame; onde não há nada
  não se pinta faixa. Só as repetições de um loop ficam numa faixa, porque ele as quis "por dentro".
- **Câmara em tempo real** (`Session::Shoot`): o botão vermelho, na câmara. Vê-se por ela; ao pousar o dedo a animação anda, um dedo arrasta o que se vê, dois
  aproximam e rodam. Pára no fim da animação (uma imagem parada não tem fim) ou 450 ms depois de levantar. O gesto fica em poucos keyframes (`motion::record`).
- Falta o dono ver no telemóvel.

## Gravar voz

`studio_voice.hpp` (o microfone em abstrato, o gravador, o WAV), `studio_phonemic.hpp` (AAudio), `Session::dub` (a animação a andar), a tira `Popup::Voice`.

- O microfone liga-se devagar: a animação só começa quando ele já ouve, e `Recorder::take` deita fora o que veio antes, pelas horas que o telemóvel dá.
- A gravar, a animação anda calada (o altifalante entrava no microfone) e pára no último frame, sem voltar ao princípio.
- A autorização do microfone só se pede quando se vai gravar (`media::Source::askVoice`). Sair da app a meio guarda o que se gravou.
- Está na mesma linha de "Adicionar som", no menu das camadas.

## Boca que fala

`studio_mouth.hpp` (o ouvido: do som à boca de cada frame), `studio_mouthdata.hpp` (os pesos da rede), `studio_lips.hpp` (as bocas prontas e quem ouve noutro fio), `Session::speak`/`setMouth`, a tira `Btn::Mouth`. Abre-se no menu do som.

- A camada que fala tem `Layer::mouths`: um desenho por boca, partilhado por todos os frames dela. Redesenhar uma muda-a em todos.
- Ouvir outra vez usa a mesma camada e as bocas da pessoa; só mexe nos frames onde há som. Tudo num passo de desfazer.
- A rede foi ensinada por nós com vozes do conjunto FLEURS (CC BY 4.0; o crédito está em `studio_mouthdata.hpp` e tem de lá ficar). Acerta 77% dos instantes de 10 ms em frases que nunca ouviu (as pessoas podem ser as mesmas). Só lhe interessa a forma do som, não a língua.
- Mudar as contas de `listen` obriga a ensinar a rede outra vez.

## Desenhos do meio

`studio_tween.hpp` (que linha vai para onde, e as linhas a caminho), `studio_midway.hpp` (o lugar no tempo e os baldes), `Session::startBetween`/`tickBetween`, a tira `Btn::Between`. Abre-se nas ações dos frames ("Do meio").

- Cada linha acompanha a volta e o tamanho que mudou: um braço roda em arco, não encolhe a meio. Emparelham-se todas de uma vez; o que a pessoa liga com o dedo manda sempre (`Links`).
- Os baldes não se torcem: pintam-se de novo em cada desenho. Se a tinta fosse sair, não se pinta e diz-se.
- As linhas ficam logo; os baldes pintam-se um desenho de cada vez, no `tick`. O grupo de desfazer fica aberto até ao fim: enquanto `betweening()`, nada mais mexe no projeto.
- Linhas recortadas pelo laço e imagens não se torcem.

## Ossos

`studio_bones.hpp` (contas), `studio_flex.hpp` (a malha), `Session::Moving::Bones` (o dedo), a barra do movimento (os botões). Vivem na camada (`Layer::bones`).

- Todos os ossos estão marcados nos mesmos frames: `bones::timeline` é a linha do tempo deles. Mudar um por fora de `Session::change` desalinha-os.
- O desenho nunca se estica como imagem: cada osso pinta a sua zona já rodada, à resolução do ecrã, numa página (`flex::pages`), e a malha junta-as.
  A GPU (`Renderer::posed`) e a CPU (`dpaint::paintPosed`) partem da mesma malha; `studio_gpu_test` compara as duas e o filme. O que se guarda pintado leva a pose
  (`Cel::pose`, `film::Sheet::skin`, `export::Seen::skin`).
- Numa camada dobrada não se desenha: o primeiro toque mostra-a em repouso nesse frame (`rest_`), e daí em diante desenha-se. `S.unrest()` antes de exportar.
- Abre-se em Ossos, na mesma linha do Movimento no menu da camada (o menu não cresce). O botão do osso troca entre pô-los e mexê-los; a pô-los, o lixo tira o osso escolhido.
- **IK e FK** (pedido do dono: "ossos de aplicativo profissional"). `bones::pull` resolve cadeias de qualquer tamanho, com limites e elástico; a cadeia pára onde sai mais do que um osso.
  Uma ponta presa à folha é um segundo canal (`Bone::goal`: lugar e, na transparência, quanto manda o IK); em cada frame a perna volta a resolver-se, por isso o pé não escorrega entre keyframes.
  O que sai de uma ponta presa guarda o ângulo com a folha: na memória esse ângulo é outro (`loosen`/`settle`), por isso mexe-se sempre numa `Stance` e nunca nos keyframes à mão.
- As molas (`sway`) saem só do que veio antes, sem estado: cada frame dá o mesmo por qualquer ordem. Ao marcar a pose não se veem; veem-se a reproduzir e no vídeo.
- `Skin`: cada ponto mistura-se sobretudo com os ossos vizinhos no esqueleto. Sem isso um braço puxava a cabeça.
- Botões: `studio_rigbar.hpp`, a tira do lado contrário à barra. Todos os ossos têm keyframes nos mesmos frames; ainda não há keyframes só de um osso, nem trocar quem fica à frente a meio.

### Modo Boneco

Escolhe-se em Novo projeto (Modo: Quadro a quadro ou Boneco). `Animation::puppet` e `skeleton`: um esqueleto só, e `Layer::binds` diz que ossos mexem cada camada (vazio = todos, um = vai presa a ele, `kLoose` = nenhum).
- **`Doc::skinOf` é o único sítio que diz como uma camada se dobra**: ecrã, vídeo e filme perguntam-lhe. Nunca chamar `bones::skinAt` com `l.bones` fora dele.
- No Desenho vê-se tudo em repouso e desenha-se logo; "Animar" leva ao esqueleto. Um projeto que já tem ossos abre lá.
- Ao acabar de pôr os ossos pela primeira vez, `autoTie` liga cada parte aos ossos que tem em cima. **Não há esqueletos prontos** (pedido do dono): os ossos põe-os sempre a pessoa; `learn::dummy` é só para as folhas de treino.
- No ficheiro: registo Extra 4 (o 3 é o do filme) e o bloco `BIND`; os ossos profissionais são o bloco `JINT`. Projetos sem isto gravam-se como antes.
- Teste: `studio_puppet_test`.

## Malha

`studio_net.hpp` (contas e pincéis), `Session::Moving::Net` (o dedo), `studio_netbar.hpp` (a tira). Vive na camada (`Layer::net`, bloco `NETW`). Abre-se em Malha, na linha do Movimento e dos Ossos.

- **Três maneiras de a fazer** (pedido do dono): Automática (segue a forma do desenho), Grade, e à mão (contornar o sítio com o dedo, pôr ou mudar pontos, tirá-los, cortar ligações). Sem malha, a tira abre a fazê-la
  (`Session::knitting`, com o desenho em repouso); "Mexer" passa aos pincéis e o botão do triângulo volta. Mudar de maneira ou de pontos leva o que já se animou (`net::carried`, `added`, `without`, `placed`).
- `studio_weave.hpp`: pontos soltos ligados em triângulos e a superfície lisa por cima deles (`Sheet`), que passa por cada ponto. `Net::web` diz que a malha é destas; sem ele é a grelha.
- `Net::cuts`: ligações cortadas. A superfície é a mesma; o que muda é que os pincéis só mexem na parte onde o dedo pousou (`net::island`). A automática corta sozinha o que passa por onde não há desenho.
- À mão, os pontos do contorno ficam presos onde o desenho continua para lá dele (`net::fasten`): o resto não se mexe.
- Na grade, uma grelha à volta do desenho; cada keyframe (`net::Shape`) guarda quanto se afastou cada ponto. Entre pontos a superfície é curva (`net::Bent`), por isso o desenho não faz bicos.
- `net::timeline` é a linha do tempo; muda-se por `Session::change` (`net::timed` leva as mudanças de volta). A malha só passa a existir no projeto quando se mexe nela.
- Primeiro a malha, depois os ossos: `bones::Skin` junta as duas, e quem pinta (GPU, CPU, filme) não sabe qual é qual.
- **Onde a malha estica, o desenho pinta-se já maior** (`flex::pages`, vários tamanhos por osso): nunca se aumenta uma imagem.
- Pincéis (`net::Brush`): puxar um ponto, empurrar, inchar, encolher, torcer, alisar, repor, prender. `detail::fair` não deixa uma casa da grelha virar-se do avesso. Os do tempo andam em `kneadOn`, no `tick`.
- Mudar o número de pontos (`net::dense`) mantém a forma de todos os keyframes. No modo Boneco a tira dos ossos tem um botão para a malha da camada, e o Pronto dela volta aos ossos.
- Testes: `studio_net_test`, e em `studio_gpu_test` a malha por cima dos ossos.

## Som

- `studio_sound.hpp`: faixas (mover, aparar, partir), abrir a 48 kHz, misturar e tocar; guardado em `Doc::tracks` (registo Extra) e com desfazer. Guarda-se o
  ficheiro original; mexer num pedaço nunca o altera.
- `studio_stage.hpp`: o som do projeto aberto (`Stage`) e importar noutro fio (`Listener`). **Na reprodução quem manda é o som que se ouve** (`Speaker::heard`):
  a imagem segue-o. Sem som, ou se o altifalante não arranca em 0,9 s, vai pelo relógio.
- `studio_tracks.hpp`: as faixas na timeline, por baixo das camadas (2 à vista, 4 com a barra aberta). Tocar escolhe; só o pedaço escolhido se mexe e
  se apara (senão desliza-se a fita), pelas pegas brancas, com as medidas das dos frames (pedido do dono); a timeline cresce enquanto se estica; tocar outra vez abre o menu (volume, entrada e saída suaves, animar até ao fim do som, partir, duplicar, apagar).
- Importar: Adicionar som, nos três pontinhos ao pé das camadas (pedido do dono em 28/12/2026; não no menu principal), abre **os ficheiros do próprio telemóvel**, só com os sons (pedido do dono: como a galeria, sem lista nossa;
  `Popup::Sounds` fica para a autorização e para um Android que não os abra), ou Partilhar/Abrir com um som. É a mesma ideia da galeria: tira-se o acesso
  antigo, abre-se (`OPEN_DOCUMENT`) e no fim `Gallery::heard` procura a que som a app ficou com acesso. O endereço depende da pasta por onde se chegou a ele:
  `media::addresses`. Lido no código do Android 15, **falta ver no telemóvel**. Um som que o Android não tenha na lista dele não se reconhece. Cada um entra numa faixa nova, no frame atual. Num projeto ainda com um só
  frame a animação passa a durar o que dura o som (`Session::followSound`). Um vídeo importado traz o som dele no mesmo passo de desfazer. A faixa fica à vista e escolhida; sem som, ou se não se conseguiu tirar, um aviso di-lo.
  `ear::Track` procura a pista por três caminhos, o primeiro igual ao das imagens: um telemóvel que abre o vídeo tem de lhe abrir o som.
- Só no telemóvel, **sem teste no computador**: `studio_speaker.hpp` (AAudio), `studio_ear.hpp` (abrir MP3/AAC/OGG, tirar o som de um vídeo, AAC do vídeo
  exportado), a lista em `studio_gallery.hpp`.

## Janela de referência

`studio_reference.hpp`: o botão da imagem na barra. Sem nenhuma, escolhe-se na galeria; depois mostra e esconde; segurar escolhe outra. Arrasta-se,
aumenta-se pelo canto, dois dedos ampliam a imagem, três opacidades. Fica em `referencia.img` na pasta do projeto; não entra no desenho nem no desfazer.

## Exportar

- Menu do projeto, ou ⋮ da lista: painel pequeno: **Vídeo** (MP4 em Filmes), **GIF** (em Imagens), **PNG** (ZIP com um por frame) e **Projeto** (ZIP em Transferências). No vídeo
  pergunta-se com ou sem guias; no GIF e no PNG também com ou sem fundo. No fim o
  painel fecha-se sozinho e fica uma mensagem pequena 3 s (pedido do dono: sem Fechar nem Partilhar). Durante a exportação só se vê o cartão do progresso; Parar não deixa nada para trás.
- `studio_stills.hpp`: os destinos GIF e PNG, com escritores nossos (`studio_gif.hpp`, `studio_deflate.hpp`, `zip::Writer`). O GIF vai a 480 ou 720 e, até 255 cores por imagem, não perde nada.
  Sem fundo, quem pinta não põe o papel (`Sink::clear`, `Look::bare`) e o fio que escreve desfaz a multiplicação pela transparência. As guias pintam-se também nesse fio.
- `studio_export.hpp` (`Exporter`): o fio principal pinta uma imagem por volta e outro fio escreve. Frames seguidos com os mesmos desenhos
  pintam-se uma vez (`takesOf`). Sem GPU pinta-se na CPU. `Desk::deliver` liga-o à interface; `out::Device` é o que só o telemóvel faz.
- Pinta-se com `Renderer::film`, num segundo Renderer, para o do ecrã não perder nada: o mesmo código do ecrã, ao tamanho do vídeo (nunca
  uma imagem esticada). O teste da GPU exige zero píxeis de diferença para o ecrã.
- `studio_outbox.hpp`: o MP4 (AMediaCodec, AMediaMuxer), pôr na galeria (MediaStore). Antes de cada vídeo faz-se um pequeno de
  prova e lê-se, para saber a ordem das cores que este telemóvel quer. Sem teste no computador.
- Um projeto exportado é um ZIP com `projeto.studio` lá dentro: volta pelo mesmo caminho das sequências (Partilhar ou Abrir com) e fica
  como um projeto novo (`Desk::adopt`).

## Ecrã inicial: os setores

Pedido do dono: os setores bem separados, com a troca animada. À esquerda uma barra com Animação, Modelar, Editar e Fotos (`home::Sector`; Aprender e Definições em baixo). Cada setor tem os seus
projetos, título, botão de criar e lições. **Nenhum setor tem cor própria** (pedido do dono em 30/12/2026): todos usam o azul da ação. Fica guardado em que setor se estava (`setor.txt`).
- **Editar**: um projeto de vídeo é um projeto normal com `sector = video` nos dados (`shelf::Card::cut`): abre direto no Studio, com as ferramentas de editor; sair volta à lista.
- Um setor novo é uma linha em `Sector` e nas tabelas do `Home`. O `studio_sector_test` percorre-os todos com os dedos.

## Editor de vídeo

O dono: "Isso não é editor de animação, é editor de vídeo". **Nunca se pergunta formato nem FPS antes de abrir.** "+ Novo vídeo" abre a galeria (`Home::filming_`, `home::Haul`); o projeto só nasce depois de se
escolher (`Desk::film`), com a folha e as imagens por segundo do primeiro que se consiga abrir; desistir não deixa nada. `Suite::enter(S, edits)`: com `edits_`, ferramentas com nome; à direita com o ecrã deitado, em baixo com ele ao alto. O Studio de uma animação fica como era, mais a Velocidade.
- **Uma fila só** (o dono: "separar todas as ferramentas que têm relação uma com a outra em menus"): à vista as de sempre, as outras por famílias (`families()`): Som, Cor, Movimento e Mais com um pedaço
  escolhido; Tela e Animação sem nenhum. Tocar abre a fila da família; a seta, o botão de voltar ou escolher outra coisa fecham-na. Uma família com uma só ferramenta possível mostra logo essa ferramenta.
  Uma ferramenta nova entra numa família, não na fila principal.
- **Deitado ou ao alto**: o editor vira com o telemóvel, como a pessoa quiser (`turnScreen`); o resto da app é sempre deitado. Virar não fecha painéis nem perde a escolha (studio_editor_test).
- **Formato**: `Film::w/h` (0 = o da folha). `film::screenOf` dá o quadro do filme com o meio da folha: quem desenha um filme usa-o, nunca `S.field()`. `film::reshape` contém sempre a folha inteira, por isso nada muda de tamanho.
- **Fundo**: `Film::back` (-1 = branco, como dantes); gravado na versão 8 do filme só quando existe. Um vídeo novo começa com preto.
- **Velocidade**: de 0,1x a 10x, normal ao meio. O som vai atrás (`pdoc::Clip::speed`, `Mix::stretched`), e o tom muda com ela: não há correção do tom.
- **Exportar**: 480/720/1080 e 24/25/30/60 escolhem-se aí (`exportRate`, 0 = as que o filme pede).
- **Filtros e ajustes de cor** (`studio_grade.hpp`; na GPU `studio_glgrade.hpp`, com as mesmas contas): cada pedaço tem um `Grade`: um filtro (`kLooks`) com a sua força e, por cima, onze ajustes (`Knob`: gravam-se
  por esta ordem, um novo entra no fim). Um pedaço com cor pinta-se sozinho e só depois se junta (`put` no `studio_gpu.hpp`, `Dye` no `studio_cover.hpp`); sem cor nada muda nem custa. Versão 9 do filme, só quando há cor.
  O painel fica no lugar da fita (`Open::Filter`, `Open::Adjust`); segurar no filme mostra como era; o botão de baixo põe a mesma cor no filme todo. No Studio de uma animação há só o botão dos filtros, e de lá passa-se aos ajustes.
- **Efeitos** (`studio_effects.hpp`): 80, em oito famílias (`kEntries`: gravam-se pelo número, um novo entra no fim). Cada um escreve-se **uma vez** com `STUDIO_FX`, na língua que o C++ e a placa têm em comum, e corre nos dois
  (`studio_gleffects.hpp`): o ecrã e o vídeo não podem sair diferentes. Até seis por pedaço (`Piece::effects`), com força e segundo cursor em keyframes (`Knot`) e rapidez. Versão 10 do filme, só quando há efeitos ou animações.
  O painel (`Open::Effects`): famílias, miniaturas da própria imagem, cursor e o tempo do pedaço com o losango. Segurar no filme mostra como era.
- **Passagens e animações** (`studio_passages.hpp`): 44 passagens (`Joint`, `crossAt`), 23 maneiras de entrar e sair (`Come`) e 14 de mexer sem parar (`Loop`); também gravadas por ordem. Cada uma é só uma conta: para onde o quadro vai,
  quanto se vê e que efeitos leva; a pintura não sabe que existem. O mesmo painel (`shelved()`), com miniaturas que se mexem: fazem-se poucas por imagem (`budget`), para o ecrã nunca esperar. Cortar um pedaço deixa a entrada numa metade e a saída na outra.
- **Recortar, máscaras, curvas, misturar, congelar, espelhar e camada de ajuste** (`studio_trims.hpp`, `Piece::crop/mask/mode/still`, `Grade::curves`, `film::Coat`): versão 11 do filme, com um número de partes que cada pedaço traz (`more(p)`).
  A mistura faz-se com o que está mesmo por baixo; a camada de ajuste muda tudo o que está abaixo dela.
- **Textos e formas** (`studio_text.hpp`, `studio_figure.hpp`): um `Look` diz letra, cor, degradê, contorno, sombra, brilho, placa, linhas e arco. `text::paint` faz tudo em C++ e a placa só mostra essa imagem: ecrã e vídeo não podem sair diferentes.
  Uma forma (`Look::figure`, `figure::Kind`: gravam-se pelo número, uma nova entra no fim) é um texto sem letras, e por isso tem os mesmos estilos, efeitos, animações e keyframes. Um estilo pronto (`kStyles`) dá as cores e não mexe na letra nem no arranjo.
  No editor o painel é `Open::Dress`; no Studio de uma animação continua o painel simples (`Open::Look`). Uma cor nova da `Look` entra no fim de `kMore`.
- **O som a entrar e a sair** (`Act::Rise`, `Act::Sink`): vale para o pedaço todo (`pdoc::Clip::Swell`), mesmo que a animação tenha vários sons seguidos; a onda na fita mostra-o.
- **Dobrar** (`studio_warp.hpp`, `Piece::warp`): 4×4 pontos e uma superfície lisa por eles, com keyframes no tempo da fonte e 12 formas feitas. É um passo da fila de efeitos (`fx::kFolding`), depois do recorte e da máscara; a placa e o processador pintam a mesma rede de triângulos. Bandeira 64 em `more(p)`.
- **Curva de velocidade** (`film::Ramp`, `kRamps`): `speed` é a média e a curva diz como muda pelo caminho. O tempo de um pedaço conta-se sempre por `passed`/`reached`, nunca por `toSource(t, speed)`; cortar deixa a cada metade a sua parte.
  O som vai em 64 bocados, cada um à sua velocidade (`pour`, em `studio_scene.hpp`). Bandeira 512 em `more(p)`. Uma curva nova entra no fim da lista.
- **Batidas** (`studio_beat.hpp`, `Piece::beats`, `Act::Beats`): ouve a música noutro fio, marca-a na fita e o que se leva ou apara agarra-se a ela (`film::snap`). As batidas não se gravam, só o pedido (bandeira 1024).
- **Voz** (família Áudio: Música, Gravar voz, Sons; e "Editar voz" num som ou vídeo; pedido do dono: "não sair voz com ruído"). `studio_recipe.hpp` (os botões, `Knob`: gravam-se por ordem, um novo entra no fim; as vozes prontas), `studio_vocal.hpp` (as contas: ruído, S, volume,
  tom sem mudar a duração, eco…; e `Kitchen`, o fio que as faz), `studio_console.hpp` (a mesa, no lugar da fita), `studio_foley.hpp` (28 sons feitos por contas). O som original nunca muda: `Piece::voice` é só a receita (bandeira 2048 em `more(p)`); a voz tratada fica em memória ou no disco temporário e refaz-se.
  Enquanto se faz, ouve-se a anterior (`Mix`, `spare`); exportar espera por ela (`waiting`), por isso sai o que se ouviu. Mudar a voz vale para todos os bocados do mesmo som com a mesma receita. "Cortar pausas" é `film::dense`. Uma voz gravada aqui entra com a receita "Limpa", e o filme anda calado a gravar.
- **Desenhar por cima** (`Act::Draw`; pedido do dono: um boneco no ombro de quem fala): leva o filme, a linha do tempo e o som para o flipbook. A imagem do vídeo é só para ver por trás da folha
  (`Session::backdrop`): não entra na animação nem no que se exporta dela. Rolar a fita mostra e ouve cada frame, como a tocar sem estar a tocar.
- Com o ecrã ao alto cabem oito ferramentas na fila (`kInRow`); a mais, o Desenhar passa para o princípio de "Mais". O teste mede cada botão.
- Falta: vídeo ao contrário. Testes: `studio_console_test` e `studio_vocal_test` (voz), `studio_beat_test`, `studio_editor_test`, de ponta a ponta, `studio_trims_test`, `studio_lettering_test`, `studio_grade_test`, `studio_effects_test`, `studio_passages_test` e o da GPU; `studio_glfx_test` compara cada efeito na placa e no processador
  (precisa de EGL, fora da CI). **Ainda não visto no telemóvel.**

- **Amostras dos painéis** (filtros, efeitos, passagens, máscaras; o dono: "pouco nítidas"): partem de uma imagem de perto, com pontos para encher o quadradinho (`Suite::close` para desenhos, `clip::Stills::close` para vídeos),
  reduzida pela média e pousada em píxeis certos. Nunca partir das miniaturas da fita, que têm 60 a 72 de altura e ficavam esticadas.

## Editor de fotos

Um setor à parte (`Sector::Photo`, `sector = photo`). Uma fotografia é um filme de um só instante em que **cada faixa tem um pedaço, e a faixa é a camada** (`studio_layers.hpp`): cor, efeitos, máscaras, textos, formas e misturas são os do editor de vídeo.
- `Suite::photo_` / `Reel::still`: o mesmo ecrã sem tempo. Em baixo a pilha das camadas (arrasta-se para mudar a ordem) e uma fila de ferramentas. Dois dedos aproximam a vista; com uma camada de cima escolhida, mexem nela.
- `studio_darkroom.hpp` (`Darkroom`): retocar (`studio_retouch.hpp`: manchas, carimbo, pele, clarear, escurecer…) e cortar/endireitar. O retoque escreve uma imagem nova e **a original fica guardada** num desenho escondido (`Session::reshoot`, `firstShot`);
  o que sobra dos retoques sai ao voltar a abrir (`sweep`). O corte é só um número (`Film::cut`, `Trimmed`, versão 12 do filme): volta-se atrás quando se quiser.
- O que se junta entra direito e ao meio do que se vê, mesmo com a fotografia endireitada (`Reel::upright`).
- Exporta em PNG ou JPG (`studio_jpeg.hpp`, nosso) do tamanho original. Testes: `studio_photo_ui_test` (de ponta a ponta), `studio_layers_test`, `studio_retouch_test`. **Ainda não visto no telemóvel.**

## Pro (a conta)

Só no ramo do Pro (`pro-testes` e os que saem dele), com a loja de testes da Polar. **`pro::on()` (`studio_pro.hpp`) é o único sítio que diz se a pessoa tem o Pro**; nas ferramentas pergunta-se `pro::may()`, que é o mesmo mais as lições (a folha de treino não se guarda).
- **O que é do Pro** (o dono: "Sim, bloqueia essas ferramentas para quem não tem Pro"), em `pro::Tool`: ossos e Modo Boneco, malha, distância da câmara, 3D (cena nova e cenário 3D num filme), editor de vídeo (vídeo novo), gravar voz (na camada e no Modo Studio) e boca que fala, GIF e fundo transparente. Tudo o resto é grátis: desenhar, camadas, pincéis, movimento, Modo Studio, sons, fotografias, exportar em vídeo, PNG com papel e projeto.
- **Só se pergunta à entrada da ferramenta** (`Ui::locked`, `Home::locked`). Um projeto que já as usa abre, toca e exporta em vídeo na mesma: ninguém perde trabalho. Uma cena 3D ou um vídeo já feitos continuam a abrir.
- As lições das ferramentas do Pro veem-se e fazem-se sem ele, com a etiqueta ao lado (o dono: "pode ver sim, para incentivar ele a assinar"). Fora da lição a ferramenta está fechada.
- Quem não tem o Pro vê uma etiqueta pequena "Pro" (`ui::proMark`). Tocar leva à montra dessa ferramenta (`Home::offer`) e, ao sair, volta-se ao mesmo projeto, frame e camada. Uma ferramenta nova do Pro: entra em `pro::Tool`, na montra e em `studio_lock_test`.
- **Sem chaves nem códigos de licença** (o dono: "não queremos usar códigos que qualquer um pode pegar"): o Pro é da conta. Entra-se com email e senha (Supabase; pedido do dono em 31/12) ou com o Google. Criar conta e "esqueci-me da senha" mandam um email com um código e um link: o código escreve-se na app; o link volta por `animationstudio://entrar` e só vale com o segredo que ficou na app (PKCE, `Account::challenge`). Um link que traga a sessão já feita nunca se aceita. **A senha nunca se grava** (nem no ficheiro da conta, nem nas notas): vive só no ecrã enquanto se escreve, e o teclado do telemóvel recebe-a como senha (não a aprende). Pelo menos 8 letras (`pro::kShortest`). O servidor (`servidor/conta`, ver `servidor/LEIA-ME.md`) pergunta à loja e devolve uma **autorização assinada** (Ed25519), com prazo de 14 dias e presa a esta instalação (sha256 do ANDROID_ID). `studio_account.hpp` (`pro::Account`) confere a assinatura com a chave pública `kSigner`, a instalação, a conta, o prazo e o relógio atrasado; pergunta ao servidor de 6 em 6 horas e ao abrir o ecrã do Pro; sem internet vale até acabar.
- **A sessão é para sempre** (o dono: "login permanente, tipo de outros aplicativos como Claude e ChatGPT"): entra-se uma vez. Só acaba se a pessoa sair, apagar a conta ou desinstalar, ou se o próprio servidor de contas recusar a renovação (400/401/403). Sem rede, servidor em baixo, um segundo "entrar" da função ou uma renovação cortada a meio nunca a apagam. A sessão nova grava-se logo que chega (`conta.txt.sessao`, escrita inteira e confirmada no disco antes de trocar), mesmo noutro fio; sair entretanto não a deixa voltar (`Disk::epoch`). Os testes disto estão em `studio_pro_test`. `studio_seal.hpp`: SHA-256, SHA-512 e a verificação Ed25519, nossos.
- **Nunca falar de "aparelho", de "trocar" nem do telemóvel onde está instalado nos ecrãs** (o dono: "ficam muito medíocres e os usuários vão desconfiar"). O limite de instalações faz-se sozinho no servidor (3 ao mesmo tempo; a mais antiga sai sem perguntar).
- **Nunca pôr um segredo na app nem no repositório** (é público). A chave pública do Supabase pode estar à vista. A conta fica em `no_backup/conta.txt`, para uma cópia de segurança não a levar para outro telemóvel. Os testes usam uma chave só deles (`tests/seal_cases.py`, `Account::defaults()`).
- **O Google abre uma folha das contas por cima do app** (`studio_googlesheet.hpp` e `Folha.java`, Credential Manager): o token vai ao servidor de contas com um nonce que fica só em memória (`Account::sheetNonce`, `withGoogle`). Precisa do ID do cliente Web (`-PgoogleCliente=…`, não é segredo). Sem ele, sem serviços do Google ou sem conta no telemóvel, abre-se o navegador do telemóvel como dantes, com PKCE, e volta por `animationstudio://entrar` (o `activity-alias` Entrar no manifesto): `studio_door.hpp` guarda a volta num ficheiro e chama a app.
- Os ecrãs de entrar (pedido do dono): tudo ao meio, pílulas (campos e botões com o mesmo arredondado), peças a entrar uma a uma pela curva do Material 3, campo que ganha cor ao tocar, botão cinzento enquanto falta alguma coisa, roda e visto ao entrar, tremer e motivo escrito no erro. Com as animações tiradas no Android (`door::still`, `Counter::calm`) aparece tudo já no sítio. `ferramentas/montra/entrar.cpp` grava o fluxo.
- `studio_courier.hpp`: os pedidos à internet, por JNI.
- `studio_counter.hpp`: o ecrã todo do Pro (planos, entrar, o código, pagar, "Tens o Pro", recibos, sair e apagar a conta com dois toques). `studio_home.hpp` só lhe passa a vez.
- `studio_showcase.hpp`: a montra. Cada ferramenta do plano é **uma gravação curta da app verdadeira** (o dono recusou desenhos: "animações baratas"), em `app/src/main/assets/montra/` (~1 MB), copiadas ao abrir para `no_backup/montra` e tocadas pelo descodificador do telemóvel (`studio_montra.hpp`, fora do fio principal). Fazem-se outra vez com `ferramentas/montra/grava*.cpp` quando a interface muda (800×400, BT.709). Nos testes lê-as o ffmpeg (`tests/ffmpeg_clip.hpp`, `MONTRA=<pasta>`). Só entram ferramentas que existem. Desenha-se a 30 imagens por segundo e só enquanto se vê (`Home::lively`).
- Entrar: primeiro um ecrã com "Continuar com o Google" e "Continuar com o email" (`Stage::Start`), depois o email.
- **A loja está atrás de um só ponto** (`studio_pro.hpp`: `STUDIO_STORE_PAGES`, `STUDIO_PRO_API`, `STUDIO_STORE_TRIAL`): que páginas de pagamento se abrem e a quem se pergunta se está pago. Nos ecrãs nunca se escreve o nome do processador (o dono trocou a Polar pela Paddle em 01/01/2027).
- **Planos** (o dono, 01/01/2027: mensal 2,99 USD e anual 24,99 USD, sem compra única; quem já tem o vitalício de teste não o perde): `Counter::kPlans`. A poupança do anual calcula-se dos preços (`saved`), e o botão diz sempre o total e que renova. A conta já não aparece no Pro: lá só os recursos, os preços e a compra; sem conta, Continuar leva aos ecrãs de entrar e segue para o pagamento.
- **Quem tem o Pro** (`Counter::drawMine`; o dono em 02/01/2027: "refaz" e "deixa mais vivo"): à esquerda as gravações; à direita o visto (onda e riscos de cor quando o Pro acabou de ficar ativo, depois respira), o cartão do plano tal como o servidor o diz (a única data é a do fim de um mensal cancelado, `ends`) e o botão vivo (`liveKey`). **Não há "Recibos e cancelar" solto** (o dono: "feio e medíocre"): o cartão do plano abre "Gerir plano" (`handleRows`), com Recibos e faturas e Cancelar a renovação em linhas separadas, as duas na página segura da loja. `ferramentas/montra/tenho.cpp` grava-o em cada plano.
- **Nome e foto da pessoa**: `user_metadata.nome` no servidor de contas (`Account::rename`, `person()`); sem ele, o nome que o Google deu. A foto (`setFace`, `dropFace`, `studio_avatar.hpp` para o recorte em círculo) vai para o balde privado `perfis` (só a própria pessoa, JPEG até 256 KB) e fica guardada ao lado da conta; sem ela, a do Google. O site lê o mesmo campo.
- **A Conta nas Definições** (o dono, 02/01/2027: "não está bonita e organizada"): à esquerda a pessoa (foto grande, que se toca para a mudar, nome, email, plano); à direita uma linha por grupo: Nome, O teu plano (ícone da coroa, `kCrown`, escolhido por ele) e Terminar sessão; Apagar a conta à parte, pequeno. Sem linha para a foto (ele: tocar na foto chega). `ferramentas/montra/conta.cpp` desenha-a para cada caso.
- **Sair e apagar a conta com a nuvem ligada**: se há projetos por guardar na nuvem (`ferry().pending()`) ou só lá (`onlyThere()`), terminar sessão pergunta antes e a pergunta de apagar a conta diz o mesmo; com projetos só na nuvem há "Trazer tudo primeiro" (`bringAll()`). Sem nuvem ou sem diferenças, sai logo.
- **Entrar não espera pelo plano**: a sessão mostra-se logo que o servidor de contas a dá (`News::In`) e o plano pergunta-se a seguir (`planNext_`, `settling()`); a função da conta demora 2 a 4 s a frio. O que corre de fundo (a foto, o plano) é `quiet_`: um pedido da pessoa espera por ele (`queued_`) em vez de falhar. Para saber se a pessoa está à espera usa-se `busy()`, nunca `working()`.
- **Barra do Android escondida** (`studio_immersive.hpp`): modo imersivo transitório, reposto ao voltar o foco; o meio das beiras fica para a app. **Recorte da câmara**: a janela vai até à beira (`shortEdges` no tema) e a app fica no retângulo que a câmara não tapa (`Bars::safe`); as faixas ao lado levam a cor da beira da app (`margins`). Na GPU, tudo o que se pinta na janela anda `gl::origin()`: usar sempre `gl::port` e `gl::cut` (`studio_glport.hpp`), nunca `glViewport`/`glScissor`. No telemóvel voltar só sai do projeto à segunda vez (`Desk::askTwice`).
- Movimento do Pro: cartões que sobem em mola e afundam ao toque (`spring`, `pushed`), moldura que salta de um plano para o outro, luz que corre no botão e total que rola. Com as animações tiradas no Android, tudo parado.
- `studio_till.hpp` (`pro::Till`): a conta pede a página do pagamento ao servidor; daqui pergunta-se à loja de 3 em 3 segundos se está paga, e depois à conta, que traz o Pro. Só se abrem páginas dos sítios de `pro::storePage`.
- `studio_shopfront.hpp`: colar, e o navegador embutido. **A barra é desenhada pela app; o Android só põe a página**, num `Dialog` com `WebView` no retângulo que `Counter::webBox` lhe dá. Enquanto se paga o ecrã fica ao alto, para se escrever o cartão, e depois volta a ficar de lado.
- Gradle: `-Ploja=play` tira a compra e o navegador (o AAB já sai assim; entrar na conta fica); `-Ppolar=producao` liga à loja a sério (os planos estão no servidor).
- Testes: `studio_seal_test` (as assinaturas), `studio_pro_test` (a conta e os ataques do lado da app) e `studio_till_test` (entrar, pagar e o ecrã), com um servidor, uma loja e um navegador a fingir. **O navegador, o Google e o colar só se podem ver no telemóvel.**

## Nuvem

Guardar os projetos na conta (Cloudflare R2, 200 MB grátis, 5 GB no Pro; decisão do dono em 01/01/2027). **Ainda não ligada no servidor verdadeiro**: `-Pnuvem=sim` liga-a na app, depois disso. Tudo em `servidor/NUVEM.md`.
- `cloud::Ferry` trabalha noutro fio e prepara à parte; **quem mexe na estante é só o fio do ecrã** (`Desk::sync` → `Ferry::tick`). Nunca se troca um projeto aberto, nem um que tenha alguma coisa por enviar.
- Mudou em dois sítios: ficam os dois. Só abrir e fechar não é mudar (`Manifest::core` não conta com a capa).
- Antes de sair ou de apagar a conta: `Ferry::pending()` (por guardar), `onlyThere()` (só na nuvem) e `bringAll()` (trazer tudo).
- Um ficheiro novo na pasta do projeto só vai para a nuvem se `cloud::known` o conhecer. Testes: `studio_cloud_test` (CI) e `studio_cloud_live_test` (à mão, com a cópia do servidor).

## Setor 3D

Um setor à parte do Desenho e do Studio (pedido do dono): modela-se uma cena e leva-se para uma animação. Entra-se pela barra dos setores (ver "Ecrã inicial").
- `studio_solid.hpp` (`solid::`): a malha (faces com qualquer número de cantos), as formas e as operações: extrudar, moldura, chanfrar (com degraus), cortar em anel (vários), dividir, juntar, fechar, virar, suavizar, ponte, dissolver, separar.
  Só contas. Uma operação que não dá devolve falso e deixa a malha como estava.
- `studio_maker.hpp` (`maker::`): a cena (objetos, tintas), o desfazer (`Bench`: cada gesto é um passo), gravar e ler (`cena.3d`; estragado, abre a cópia anterior) e passar para `world::World`.
- `studio_key3d.hpp` (`key3d::`): os keyframes da cena 3D (objetos e câmara), só contas. Suave não para nos keyframes do meio nem passa do
  marcado; cada keyframe guarda as voltas inteiras (`rounds`, `axis`), senão rodar 360° ficava parado. `mark()` acerta-as ao pôr um no meio.
- `studio_dope.hpp` (`dope::Sheet`): a linha do tempo dessa cena, medidas, toques e desenho. O que cada toque faz está no `Workshop` ("animar").
  Com keyframes, `Thing::place` é onde o objeto está no frame da agulha (`Bench::pose`, que não conta para desfazer). A animar, mexer marca
  sozinho; fora disso, mexer leva a animação toda. A reproduzir não se refaz a cena: só mudam os lugares (`places()`).
- Presos (`Thing::parent`): `place` é sempre no mundo, e `local` (e os keyframes) em relação ao outro. Quem muda um `place` chama `Scene::rework`
  (leva a animação) ou `sit`, e no fim `follow()`. Apagar é por `Scene::erase`, para ninguém ficar preso ao que já não existe. Quem está preso não
  se deforma quando o outro estica (`bulk`). `maker::pivot` muda o ponto de apoio andando com a malha ao contrário.
- Para fora: `maker::animate()` mete no GLB uma medida por frame e a câmara (`glb::write` escreve `animations` e `cameras`); é por aí que o
  cenário entra a mexer nos projetos.
- **Eixos (pedido do dono, 29/12):** o **Z aponta para cima**, o X vem para a frente, o Y vai para o lado; X vermelho, Y verde, Z azul. Por dentro a ordem é a do GLB (x lado, y cima, z frente) e
  não muda: só as letras, as cores e a ordem nas filas, por `kAxisName`, `kAxisRow` e `kAxis` (`studio_workshop.hpp`). Nunca escrever `'X' + i`.
- Materiais: `studio_fabric.hpp` faz as texturas (metal, carbono, couro, pedra, relva, fumo…) por contas, sem ficheiros; `studio_sample.hpp` as amostras dos painéis Material e Luz.
  `studio_glcinema.hpp` é o acabamento (sombra dos cantos, brilho que sai para fora e, só a exportar, o arrasto do que anda depressa: tantas imagens por frame quantas o movimento pede).
- `studio_workshop.hpp` (`Workshop`): o ecrã e os dedos. Não pinta a cena: diz o que se vê (`sight()`, `studio_wire.hpp`), e quem pinta é o `studio_glworld.hpp`, o mesmo do Studio, com as linhas do
  `studio_glwire.hpp` por cima. Cada eixo acaba numa ponta que se vê e se agarra (pedido do dono): seta para mover, cubo para esticar, duas setas no aro para rodar. A cena só se repinta quando muda ou a vista anda. Sem GPU, `drawPlain`.
- **Arrumação do ecrã** (pedido do dono: "muita coisa espalhada", "espaço mais amplo"): cada coisa vive num de quatro sítios. Em cima à esquerda, um botão só com o modo (`Act::Desk`: Objeto,
  Editar, Esculpir, Animar); pontos, arestas e faces só aparecem ao lado dele em Editar. À esquerda, a barra da mão (mover, rodar, tamanho, vários). Em cima à direita, ⋮ (encaixar, sem perspetiva,
  grelha), lista e cor. Em baixo, uma doca (`strip()`) com o que se usa mais, e uma família (`kin()`) com o resto. Ferramenta nova entra na doca ou na família, nunca num botão solto; `wayTo()` diz por onde se chega lá.
- A grelha parece não ter fim: vai com quem olha, perde-se ao longe na placa gráfica (`Sight::hub/reach`), e os quadrados crescem cinco vezes de cada vez com a distância. São sempre poucas linhas.
- `Desk` abre, guarda (1,5 s depois da última mudança, noutro fio), faz a capa e exporta GLB (`studio_glbout.hpp`). Para a animação vai uma cópia em GLB: +, Cenário 3D.
- **Esculpir** (`Mode::Sculpt`, o quinto modo; precisa de um objeto escolhido). `studio_sculpt.hpp` (`sculpt::Clay`): a peça em barro, com os dez pincéis; só mexe nos pontos debaixo do dedo, e só
  esses blocos vão para a GPU. `studio_remesh.hpp`: refaz a malha em quadrados iguais e funde o que se atravessa. `studio_sculptor.hpp` (`Sculptor`): prepara o barro noutro fio, faz os
  traços a partir da linha de vista e acompanha o desfazer. Os dedos, os botões e o aro estão no `studio_workshop.hpp`.
  Ao entrar, uma peça simples ganha uns 24 mil quadrados (`solid::rounded` primeiro, para o que parecia redondo passar a sê-lo): é um passo de desfazer. Um traço é um passo só.
  Enquanto se esculpe, o objeto não está em `sight_.is` mas em `sight_.clay` (nó `seat`); a capa, `drawPlain` e exportar levam a peça que está na cena. O barro e a peça acabada têm de
  dar a mesma imagem (studio_workgl_test mede-o). O segundo dedo que chega logo (260 ms) desfaz o traço: era para andar à volta.
- **Exportar** (menu ⋮; pedido do dono: pergunta o formato): `studio_modelout.hpp`, GLB, GLTF, OBJ (num zip, com as cores e as imagens) e STL. O GLTF e o OBJ não trazem o que o formato não tem:
  o OBJ e o STL saem parados. `studio_sector_test` abre outra vez cada ficheiro e compara a forma.
- As faces (`solid::Faces`) e as malhas do `world::World` são partilhadas entre cópias: mexer numa peça não copia as outras, e a GPU guarda os pontos pela malha.
- As lições dele (`Paper::Solid`, `SolidCube`, `SolidBall`) correm dentro do `Workshop`, com o mesmo `Coach`, e fazem-se no `studio_sector_test`. `studio_workgl_test` (GPU) corre à mão, fora do CI.

- **Moldar** (`studio_forge.hpp`): as ferramentas de modelagem. **Esculpir** (`studio_relief.hpp`): 44 pincéis em 4 famílias; mexem na forma, não pintam cor.
- **Materiais e imagem** (`studio_print.hpp`): 28 materiais e a imagem do utilizador numa peça (4 maneiras de a assentar, 3 de a repetir, tamanho, rotação, relevo e lugar). Com o painel aberto a vista sobe, para a peça não ficar tapada.
- **Passagem entre setores** (`studio_passage.hpp`, `studio_glpassage.hpp`, `Kind::Iris`): um obturador ao contrário, como o dono pediu: um ponto **ao meio do ecrã**, que gira e abre até se ver a página nova. Só ao trocar de setor, nunca a partir do sítio onde se tocou, e sem mudar de cor.
- Um desenho posto num cenário fica com os pés no chão (`seat::standing`).

## Modo Studio

O botão da claquete troca entre o Desenho e o Studio. Um projeto tem várias animações: `pdoc::Doc` **é** a que está aberta e guarda as outras em `parked`;
os desenhos são de todas (`Doc::drawings`). `Doc::every` percorre-as: contas sobre o projeto inteiro (guardar, recuperar, limpar) passam por aí, nunca só por `layers`.
- `Session::openAnimation` troca de animação e guarda o desfazer de cada uma (as 8 mais recentes). Velocidade (fps) e folha são do projeto, iguais em todas.
- `studio_film.hpp`: o filme (faixas, pedaços) e as contas de cortar, aparar, mover. `studio_scene.hpp`: o que se vê num instante; o ecrã e a exportação pedem-lhe a ela.
- `studio_reel.hpp` (`film::Reel`): o filme aberto, com agulha, desfazer próprio e reprodução. Cada gesto é `preview` … `end`: um só passo de desfazer, sempre a partir de como estava.
- `studio_suite.hpp`: o ecrã e os dedos. Enquanto está ligado é ele que recebe os toques; `Ui` só lhe serve a galeria, os sons e abrir a animação para desenhar.
- Movimento de um pedaço (`Piece::move`): botão com dois losangos. Ligado, o dedo na folha marca o keyframe da agulha (o primeiro marca-se sozinho onde se entrou);
  desligado, leva o pedaço inteiro com os keyframes (`film::carry`). Os keyframes contam-se no tempo da origem: cortar, aparar e mover não mudam o que se vê.
- Gravar o gesto (`studio_take.hpp`): botão vermelho dentro de Movimento; o filme só corre enquanto o dedo mexe, e o gesto reduz-se a poucos keyframes. O cursor Suavizar refaz o último.
  Grava-se **por passagens** (pedido do dono, como o Perform do Procreate): três botões dizem o que fica gravado (lugar, tamanho, rotação); só isso se escreve e o resto
  fica da passagem anterior. Sem o lugar, um só dedo aumenta e roda à volta do meio (`Suite::reach`, `what_`).
- **Cenário 3D** (`film::World`; +, "Cenário 3D"): o ficheiro vem de outra app (Abrir com / Partilhar), porque o seletor do Android não devolve ficheiros sem Java.
  `studio_scenery.hpp` abre qualquer formato (`studio_gltf`, `studio_mesh3d` = OBJ e STL, `studio_prisma`; todos dão um `world::World`), guarda-o pronto num fio à parte
  (`scenery::cabinet`), faz as contas da vista e pinta sem GPU; `studio_glworld.hpp` pinta na GPU e **tem de dar a mesma imagem** (studio_gpu_test). O ficheiro vai inteiro
  no projeto (`keepFile`). É a mesma câmara das folhas: uma folha no plano dela e o ponto do cenário que lá está andam juntos (studio_scenery_test mede-o).
  Entra na faixa principal, por trás dos desenhos, que passam para cima (`film::behind`). Um dedo anda à volta (`Piece::turn`, `tilt`; nos keyframes `Pose::turn`, `tilt`, que nas folhas são
  sempre zero), dois levam a câmara. Sem cenários o filme grava-se exatamente como dantes (só com eles é a versão 5, e 6 se andar à volta tiver keyframes).
  No Desenho, o 3D do filme vê-se por trás da folha (`studio_backdrop.hpp`, `Session::backdrop`), no sítio exato em que o filme o mostra nesse frame
  (pedido do dono: não se adivinha onde está a cadeira). É só para ver: não sai ao exportar a animação sozinha, nem entra no balde. Liga-se e
  desliga-se nos 3 pontos das camadas, linha que só existe com cenários. Só com GPU (sem ela, o Desenho fica com o papel branco); a GPU só o volta
  a pintar quando ele muda (`setBehind`), para o traço não abrandar.
  **Os frames dele estão na linha do tempo do Desenho** (pedido do dono; `studio_solidrow.hpp`): uma linha por baixo das camadas com o que se vê do cenário em cada frame, e losangos azuis nos
  keyframes dele e da câmara do filme (`Backdrop::marks`). Os que passam do fim da animação ficam escurecidos (`Backdrop::frames`). As miniaturas pintam-se noutro fio. Um frame leva a esse frame; o nome leva
  ao Studio, onde os keyframes se marcam.
  Os materiais são **PBR** (`studio_light.hpp`: metal, rugosidade, relevo, sombra dos cantos, brilho próprio; um sol com sombras e um estúdio de luz à volta para os reflexos).
  As contas estão lá duas vezes, em C++ e em GLSL (`kGlsl`): mexer sempre nas duas. As imagens que são números (`Picture::plain`) não se leem como cores. As sombras só se
  refazem quando o cenário mexe; andar à volta não as refaz.
  **Desenhos dentro do cenário** (`Piece::seat`, `studio_seat.hpp`; botão ao lado da distância, só quando há cenários): a folha fica plantada como um cartão em pé, de frente
  para a vista em que lá foi posta; o que está à frente tapa-a, vê-se em perspetiva ao andar à volta e faz sombra. Aí `depth` vai da frente ao fundo do cenário e, vista de onde foi
  posta, não muda de sítio nem de tamanho. Cada um pinta-se à parte já do tamanho com que se vê (`seat::settle`) e é o cenário que o põe (`scenery::Pin`), na GPU e na CPU por
  igual. Camadas com distâncias diferentes são cartões diferentes. No Desenho vê-se de frente, como foi posto. Só com eles o filme é a versão 7.
- **Andar** (`Act::Walk`, `motion::Walk`, `Piece::walk` e `Pose::walk`): passear por dentro do cenário, em vez de à volta dele. Liga-se sozinho ao importar. Só dedos: um olha à
  volta; dois andam (afastar vai em frente, juntar volta, arrastar leva para os lados, cima e baixo). O dono não quer comandos por cima do filme ("parece app de criança"). O passo
  mede-se ao pousar os dedos pelo que está perto (`scenery::pace`), e fica até os levantar. Marca-se e grava-se em Movimento, como tudo o resto. Bandeiras 128 e 256 do ficheiro.
- As câmaras não se juntam (pedido do dono): "Câmara do desenho" (ícone por cima do Studio), "Câmara do filme" (+ do Studio), Andar, e a câmara da cena 3D.
- **Câmara com profundidade**: `Film::camera` é um pedaço que dura o filme todo (`film::kCamera`), com os mesmos keyframes e a mesma gravação; entra-se por +, Câmara, ou pela
  linha dela na fita. `Piece::depth` e `Piece::depths` (por camada): -100 perto, 0 o plano da câmara, 100 o horizonte, que não se mexe. As contas são só `film::seenFrom`/`lensAt`; com a
  câmara parada a distância não muda nada, e a ordem de quem tapa continua a ser a das camadas. O dedo mexe no que se vê: `Suite::within` passa o gesto para trás da câmara.
  Um filme sem câmara nem distâncias grava-se byte a byte como antes.
- Exportar o filme: `Exporter::film(S, Film, ...)`. Com desenhos abaixo de 24 por segundo o vídeo e a reprodução usam o múltiplo seguinte (`film::smooth`): 12 passa
  a 24, os desenhos trocam quando devem e o movimento não anda aos saltos. Imagens iguais seguidas pintam-se uma vez.
- A placa pinta o filme (`Renderer::draw` com `film::Scene`); sem ela, `cover::paintFilm`. `studio_gpu_test` compara as duas.
- Uma animação que cresce ou encolhe no Desenho ajusta os pedaços que a mostravam inteira (`film::follow`). Com um só frame é uma imagem parada de 3 s.
- Testes: `studio_film_test`, `studio_suite_test`, `studio_export_test`, e várias animações em `studio_rescue_test`. **Ainda não visto no telemóvel.**

## Por fazer

**Faixas avançadas, como num editor de vídeo (CapCut, YouCut)** (pedido do dono em 27/12/2026): editar tudo sem sair da app, "uma suíte completa": vídeo, imagens,
som e desenho em pedaços que se cortam, movem e sobrepõem. O desenho está em `docs/superpowers/specs/2026-12-28-modo-studio-design.md` (com o sim dele)
e a ordem do que falta também. Já há o ecrã (secção Modo Studio); o movimento nos pedaços, gravar o gesto e exportar o filme; vídeo na timeline; a seguir: texto, transições, grupos.

**Vídeo no Studio** (`studio_clip.hpp`, verificado só com um vídeo a fingir; **falta o telemóvel**). O ficheiro fica inteiro ao lado do projeto, `video-<n>.mp4`, e nunca
se converte nem se mexe nele; duplicar, exportar e importar o projeto levam-no. O que o filme já não usa apaga-se ao voltar a abrir o projeto no Studio. `clip::Player`: um fio por
pedaço, com 3 imagens à frente da agulha; a saltar mostra logo a mais perto e vai-se chegando. `clip::Booth`: no máximo 3 abertos (mais só se estiverem à vista ao mesmo tempo),
um para o ecrã e outro para exportar; o pedaço seguinte abre-se um segundo antes. Quem descodifica é `video::Reel` (o mesmo da importação). `studio_glclip.hpp`: a luz e a
cor vão cruas para a GPU e a conta da cor é a de `yuv::weights`, igual na CPU. O filme vê-se e exporta-se a `film::rate` (a do vídeo mais rápido). O som vem dentro do pedaço
(`Piece::video.voice`) e "Separar o som" faz dele um pedaço de som no mesmo instante.
Medir abertura, muitas camadas, reprodução, importar e exportar. Nas fases finais, tirar o aviso da versão, o medidor de zoom e a bolha "até ao frame N".
