# Studio Mode: especificação da Timeline

> Texto extraído do PDF original do dono do projeto (Animation_Studio_Studio_Mode_Timeline_Specification-1.pdf), sem alterar o conteúdo.
> Nota acrescentada em 28/12/2026: onde o PDF falar em Kotlin, Compose ou noutro repositório, vale a regra atual do dono (app 100% C++, ver `CLAUDE.md`).

```text
ANIMATION-STUDIO

STUDIO MODE
Especificação funcional e técnica da Timeline, Stage, animação e composição

Documento de implementação para Claude / equipa de desenvolvimento

Referência de produto: capacidades observáveis e documentadas do Procreate Dreams, traduzidas numa
especificação original para Android. Não é uma cópia do código-fonte nem uma afirmação sobre a
arquitetura interna do produto de referência.

Versão: 1.0 | Data: 21 de novembro de 2026 | Plataforma-alvo: Android (telemóveis e tablets)

Objetivo: orientar a implementação de um modo Studio completo dentro do Animation-Studio, integrado
com o mesmo documento, motor de desenho, brushes, layers, cores, canvas e painéis flutuantes.

PRINCÍPIO CENTRAL
A Timeline não é uma decoração visual. Cada botão, gesto, clip, faixa e keyframe descrito neste
documento deve executar uma operação real, persistente, reversível quando aplicável e refletida
imediatamente no Stage.

    0. Como interpretar este documento
    Este documento separa três níveis para evitar que a implementação confunda referência, requisito e
    decisão de engenharia:

     Rótulo                     Significado

     Referência funcional       Comportamento descrito na documentação oficial do Procreate Dreams. Serve como referência
                                de produto.

     Requisito Studio           Comportamento que o Animation-Studio deve implementar para atingir paridade funcional
                                pretendida.

     Decisão técnica proposta   Uma solução recomendada para Android. Não deve ser apresentada como arquitetura interna
                                do Procreate Dreams.

    Nota de rigor: funcionalidades e nomes podem mudar entre versões do Procreate Dreams. A pesquisa
    consultou documentação oficial disponível em 21/11/2026, incluindo páginas da versão 2.1. Onde a
    documentação pública não confirma uma capacidade específica, ela é marcada como recomendação ou
    extensão, não como característica confirmada.

    Escopo do Studio Mode
●    Timeline multipista com faixas, grupos e clips de diferentes tipos.
●    Stage de pré-visualização e manipulação espacial.
●    Modos Compose, Perform e Keyframe.
●    Keyframes, interpolação e curvas de easing.
●    Flipbook frame a frame, desenho e Onion Skin.
●    Áudio, vídeo, texto, imagens, filtros e composição.
●    Gestos multitoque, seleção múltipla, histórico e recuperação.
●    Arquitetura de dados, motor temporal, renderização, testes e critérios de aceitação.

    Fora do escopo desta especificação
●    Reprodução literal de ícones, ilustrações, marca, textos proprietários ou layout pixel-a-pixel do
     Procreate Dreams.
●    Compatibilidade com o formato interno proprietário do Procreate Dreams.
●    Promessas de desempenho sem medições nos dispositivos Android reais.
●    Editor de áudio profissional completo (mixagem avançada, automação complexa ou edição espectral)
     sem requisito separado.

    1. Visão do produto e experiência geral
    O Studio Mode é o ambiente de montagem, animação e composição do Animation-Studio. Deve unir o
    trabalho de desenho e animação no mesmo documento. O utilizador não deve precisar de exportar um
    desenho para outro projeto para o animar.

     Área                                     Responsabilidade                        Ligação com o documento

     Stage                                    Viewport do filme; mostra o resultado   Renderiza as tracks ativas no frame
                                              no instante do Playhead e permite       atual.
                                              manipular objetos.

     Timeline                                 Organiza conteúdo e dados temporais.    É a vista editável da estrutura temporal
                                                                                      do documento.

    Área                                 Responsabilidade                           Ligação com o documento

    Canvas / Draw & Paint                Cria e edita desenhos e Flipbooks.         Os desenhos permanecem ligados ao
                                                                                    documento principal.

    Painel de propriedades               Expõe parâmetros numéricos e               Edita o objeto ou propriedade
                                         controlos contextuais.                     selecionada.

    Barra de transporte                  Play, pause, frame anterior/seguinte,      Controla o relógio de reprodução.
                                         início/fim e modo de loop.

    Layout adaptável
●    Separador Stage/Timeline arrastável verticalmente; conservar proporção escolhida por sessão e,
     idealmente, no documento.
●    Timeline deve poder ocupar mais espaço sem destruir o Stage; em telemóveis, permitir recolher o Stage
     ou abrir a Timeline em foco.
●    Em tablets, manter Stage e Timeline visíveis em simultâneo, com painéis laterais recolhíveis.
●    O layout deve suportar orientação horizontal e vertical, sem bloquear operações essenciais.
●    A interface deve privilegiar azul e branco/cinza neutro, poucos acentos, sem néon, gradientes
     excessivos ou decoração que não tenha função.

    2. Anatomia da Timeline
    2.1 Componentes obrigatórios
    Componente                           Descrição funcional                        Comportamento esperado

    Toolbar                              Comandos globais, modos, Create,           Ações contextuais; estados ativos
                                         Multi-select, transporte e definições.     claros.

    Régua temporal                       Escala de segundos e frames.               Marcações adaptam-se ao zoom e FPS.

    Playhead                             Indicador do frame/tempo atual.            Arrastar faz scrub; Stage acompanha.

    Cabeçalho de faixa                   Nome, tipo, estado e controlos da faixa.   Selecionar, renomear, ocultar/mostrar e
                                                                                    abrir menu.

    Clip                                 Intervalo temporal de um conteúdo.         Selecionar, mover, trim, split, duplicar e
                                                                                    editar.

    Keyframe lane                        Dados animados ligados a um                Expandir, recolher, selecionar e editar
                                         clip/propriedade.                          keyframes.

    Scrollbars / navegação               Navegação horizontal e vertical.           Não interferir com drag de clips.

    Divisor Stage/Timeline               Ajuste de altura da área de trabalho.      Arrastar verticalmente.

    2.2 Régua temporal
●    Exibir segundos, subdivisões e frames; a densidade das marcações depende do zoom.
●    O frame atual deve ter indicação inequívoca e o Playhead deve alinhar-se com a grelha temporal.
●    Ao fazer zoom, manter o ponto sob os dedos aproximadamente fixo (zoom centrado no gesto).
●    Permitir navegação por arrasto na régua e por scrub direto do Playhead.
●    A precisão interna deve ser em frames inteiros, não em pixels ou floats de segundos.

    2.3 Playhead e reprodução
●    Representar uma única posição temporal global do documento.

●    Scrub manual atualiza Stage e indicadores de conteúdo ativo.
●    Reprodução deve usar relógio monotónico e compensação de atraso; não avançar um frame por
     callback de UI.
●    Suportar início, fim, play, pause, frame anterior/seguinte e saltos configuráveis.
●    Ao editar keyframe, o frame atual define a posição temporal do novo ponto.
●    Durante Perform, o Playhead assume estado visual de gravação e o sistema regista alterações com
     timestamp/frame.

    3. Tracks e hierarquia
    Tracks são contentores verticais. A ordem determina a ordem de composição: as faixas acima aparecem
    em primeiro plano e as abaixo em segundo plano. A interface deve mostrar uma pré-visualização do
    conteúdo ao longo da faixa.

     Tipo de faixa                       Conteúdos / finalidade                    Requisitos

     Content Track                       Desenhos, imagens, texto, Flipbooks e     Faixa genérica; clips independentes no
                                         áudio compatível.                         tempo.

     Video Track                         Vídeos importados e respetiva             Thumbnail strip, duração, áudio
                                         representação visual.                     associado quando separado.

     Group Track                         Contém tracks e/ou conteúdos              Expandir/recolher; transformações
                                         aninhados.                                coletivas; nesting controlado.

     Audio Track (tipo lógico)           Clips de áudio e waveform.                Sincronização temporal e controlos
                                                                                   básicos de volume/mute
                                                                                   recomendados.

    Operações de faixa
●    Criar faixa acima da faixa selecionada; criar faixa quando não existe seleção.
●    Selecionar, renomear, duplicar, cortar, copiar, colar, apagar.
●    Ocultar/mostrar conteúdo da faixa; ocultar não deve apagar dados nem impedir edição.
●    Arrastar para reordenar verticalmente; atualizar ordem de composição.
●    Recolher/expandir grupos; mover faixas para dentro/fora de grupos com validação de hierarquia.
●    Remover secção vazia de uma faixa: fechar o intervalo vazio e deslocar para a esquerda os conteúdos
     posteriores dessa faixa, com confirmação/Undo.
●    Eliminar faixa deve alertar quando contém conteúdo; operação deve ser reversível via Undo.

    Menu contextual da faixa
     Ação                                                    Regra

     Cut / Copy / Paste                                      Operar sobre faixa e conteúdos; clipboard interno tipado.

     Duplicate                                               Criar cópia independente ou referências partilhadas
                                                             explicitamente definidas; não duplicar IDs.

     Show all / Hide all                                     Alterar visibilidade de todos os clips da faixa.

     Remove empty section                                    Fechar o intervalo vazio sob o ponto selecionado e ripple
                                                             apenas nessa faixa.

     Delete track                                            Apagar faixa e descendentes, com Undo.

    4. Clips e conteúdo temporal
    4.1 Tipos de conteúdo
    Tipo                                                  Comportamento mínimo

    Drawing                                               Elemento desenhado editável; duração temporal própria.

    Flipbook                                              Contentor de animação frame a frame, com tracks internas.

    Image / Photo                                         Imagem importada, thumbnail, duração ajustável.

    Video                                                 Vídeo descodificado, duração e áudio associado/separável.

    Text                                                  Texto editável, tipografia e transformações animáveis.

    Audio                                                 Clip sonoro com waveform, posição, duração e
                                                          sincronização.

    Nested composition (extensão recomendada)             Composição reutilizável aninhada; só implementar se
                                                          arquitetura suportar avaliação recursiva.

    4.2 Create menu
●    Flipbook: cria um contentor frame a frame e abre Draw & Paint.
●    Drawing: cria um elemento de desenho a partir do frame atual; duração inicial configurável (por defeito,
     até ao fim do projeto).
●    Text: cria título/legenda com editor tipográfico e duração temporal.
●    Track: adiciona faixa vazia acima da selecionada.
●    Image/Photo: importa imagens e cria clips a partir do frame atual.
●    Video: importa vídeos, preservando a duração da origem; se ultrapassar a duração do filme, não truncar
     os dados silenciosamente.
●    File: importar formatos compatíveis, incluindo áudio; classificar cada ficheiro e encaminhar para faixa
     apropriada.

    4.3 Seleção e manipulação
●    Tap seleciona um clip; seleção visual distinta de hover/foco.
●    Arrastar no corpo desloca o clip horizontalmente; arrastar para outra faixa altera a faixa de destino.
●    Mover clip não altera duração nem keyframes relativos.
●    Bounding box no Stage permite mover, escalar, rodar e ajustar o objeto selecionado.
●    O sistema deve impedir sobreposição inválida apenas quando o tipo de faixa ou regra de conteúdo a
     proibir; em geral, clips podem coexistir.

    4.4 Trim, Split e operações de duração
     Operação                                                    Especificação

     Trim left / right                                           Alterar in/out do clip; preservar o conteúdo fonte e os dados
                                                                 fora do intervalo para eventual reextensão.

     Free Trim                                                   Trim com segundo toque modificador; preservar posição
                                                                 relativa de clips adjacentes na mesma faixa, conforme regra
                                                                 explícita.

     Split content                                               Dividir no frame do Playhead em dois clips; primeiro mantém
                                                                 segmento anterior e segundo começa no frame de corte.

     Duplicate after                                             Duplicar imediatamente depois do original, na mesma faixa.

     Fill duration                                               Estender até ao fim do filme ou até ao próximo clip da
                                                                 mesma faixa.

     Delete content                                              Remover clip e keyframes associados; Undo restaura tudo.

     Separate audio/video                                        Criar clip/track de áudio separado, mantendo sincronização e
                                                                 origem.

    Importante para a implementação: distinguir source in/out do clip e duração visível. Um trim não deve
    destruir a fonte. Split deve criar dois intervalos que referenciam a mesma fonte ou segmentos de fonte
    com offsets corretos.

    5. Modos de edição
    5.1 Compose
    Modo de organização. Permite alterar a colocação temporal e espacial sem editar diretamente os
    keyframes.
●    Mover clips na Timeline e mover objetos no Stage.
●    Escalar, rodar, esticar e fazer flip horizontal/vertical.
●    Snapping opcional ao centro, bordas, quadrantes e alinhamentos do Stage.
●    Reset de transformações de Compose sem apagar animação/keyframes.
●    Keyframe lanes podem ficar recolhidas/ocultas para priorizar organização.
●    Transformação base de Compose deve ser armazenada separadamente das transformações animadas.

    5.2 Perform
    Modo de gravação de gestos em tempo real. O utilizador manipula um elemento enquanto a reprodução
    decorre e o sistema regista keyframes.

     Ferramenta                                                  Dados registados

     Move & Scale                                                Posição X/Y, escala X/Y (ou uniforme) e rotação.

     Warp                                                        Posições dos pontos/segmentos da grelha de deformação ao
                                                                 longo do tempo.

     Distort                                                     Parâmetros de inclinação/cisalhamento ou transformação
                                                                 projetiva suportada.

     Filter: Opacity                                             Opacidade ao longo do tempo.

     Filter: Gaussian Blur                                       Raio/intensidade de blur.

     Filter: Sharpen                                             Intensidade de nitidez.

    Ferramenta                                             Dados registados

    Filter: Noise                                          Parâmetros de ruído suportados.

    Filter: HSB                                            Hue, Saturation e Brightness.

    Filter: Lens Blur                                      Parâmetros de desfoque de lente; efeito avançado opcional
                                                           condicionado pelo hardware.

●    Gravar no FPS do projeto; não no refresh rate do ecrã.
●    Aplicar motion smoothing configurável, com valor baixo para fidelidade e alto para suavização.
●    Mostrar claramente quando está armado, a gravar ou em reprodução.
●    Permitir cancelar a gravação sem deixar keyframes parciais; ou confirmar a gravação parcial.
●    Após gravação, todos os pontos devem ser editáveis no modo Keyframe.

    5.3 Keyframe
●    Modo manual para criar, selecionar, mover e apagar keyframes.
●    Selecionar uma propriedade abre/expande a lane correspondente.
●    Tocar no Playhead e escolher a propriedade cria keyframe no frame atual.
●    Alterar o valor com keyframe ativo atualiza o ponto; sem keyframe ativo, aplicar política explícita (criar
     automaticamente ou alterar valor base).
●    Opção Add keyframe at start: ao criar primeiro keyframe depois do início, criar ponto inicial com valor
     base capturado.
●    Permitir copiar/colar keyframes e deslocá-los temporalmente.
●    Mostrar easing entre pontos e permitir edição por segmento ou para toda a propriedade.

    6. Keyframe Engine e interpolação
    6.1 Modelo de dados
    Keyframe {
      id: UUID
      frame: Int
      value: TypedValue
      interpolation: InterpolationType
      easing: EasingType
      tangents?: BezierTangents
    }

    AnimatedProperty {
      id: UUID
      targetClipId: UUID
      propertyPath: String
      valueType: Float | Vec2 | Vec3 | Color | Transform | Mesh
      keyframes: List<Keyframe> // ordenada por frame
    }

    6.2 Propriedades animáveis
●    Transform: position X/Y, scale X/Y, rotation.
●    Visual: opacity, color/tint quando suportado.
●    Effects: blur, sharpen, noise, HSB, lens blur.
●    Geometry: warp mesh e parâmetros de distort.
●    Texto: parâmetros tipográficos selecionados, se o motor de texto os expuser.

●    Áudio: volume/pan como extensão recomendada, não requisito de paridade confirmado.

    6.3 Interpolação
     Curva                               Descrição                                 Uso

     Linear                              Variação proporcional ao tempo.           Movimento constante.

     Ease In                             Arranque lento, aceleração progressiva.   Entrada/arranque.

     Ease Out                            Arranque rápido, desaceleração no fim.    Paragem/chegada.

     Ease In Out                         Arranque e fim suaves.                    Movimento orgânico.

    A arquitetura deve permitir adicionar curvas Bézier personalizadas no futuro, mas a primeira versão deve
    implementar corretamente as quatro curvas acima. Interpolação de ângulos deve escolher o caminho
    angular mais curto, com opção de rotações múltiplas se necessário.

    6.4 Regras matemáticas
     t = clamp((frame - frameA) / (frameB - frameA), 0, 1)
     u = easing(t)
     value = lerp(valueA, valueB, u)

     Para vetores: interpolar cada componente.
     Para cor: interpolar em espaço de cor documentado.
     Para rotação: normalizar diferença angular ou usar quaternion.
     Para escala: proteger contra valores inválidos/zero conforme política do motor.

    6.5 Integridade temporal
●    Keyframes ordenados por frame; no máximo um keyframe por propriedade/frame, salvo modelo
     explícito de múltiplos canais.
●    Arrastar keyframe atualiza o frame e reordena a lista.
●    Apagar clip apaga keyframes dependentes; apagar keyframe não apaga clip.
●    Split de clip deve dividir ou remapear keyframes sem alterar o resultado visual antes/depois do corte.
●    Trim deve manter keyframes fora da janela em dados recuperáveis, ou definir uma política destrutiva
     claramente confirmada.

    7. Groups, Multi-select e organização
●    Multi-select permite selecionar vários clips e/ou faixas com uma área de seleção ou gesto de traçado.
●    Seleção deve ser representada por contorno/realce consistente, não por pontos coloridos decorativos.
●    A seleção pode adicionar/remover elementos sem perder os já selecionados.
●    Agrupar cria um contentor hierárquico; expandir/recolher não altera a composição.
●    Mover/transformar grupo deve aplicar transformação ao conjunto sem destruir transformações locais.
●    Aplicar keyframes ao grupo deve animar a transformação coletiva; elementos internos mantêm
     animações próprias.
●    Ungroup remove o contentor, mantendo posição temporal, ordem e conteúdo.
●    Suportar grupos dentro de grupos com profundidade limitada/configurável e proteção contra ciclos.

    A documentação oficial também descreve Timeline Edit/Multi-select e agrupamento por seleção. A
    implementação Android deve adaptar a seleção para dedo e caneta, sem depender de Apple Pencil.

    8. Flipbook e animação frame a frame
    8.1 Conceito
    Flipbook é um contentor de animação tradicional que contém múltiplas tracks de desenho e frames. Deve
    integrar-se com o documento principal: editar o Flipbook não pode criar um projeto separado.

    8.2 Funcionalidades
●    Criar Flipbook no frame atual e abrir Draw & Paint.
●    Várias tracks de desenho dentro do contentor.
●    Criar, duplicar, apagar e manter (hold) frames.
●    Controlar duração de exposição de cada desenho/frame.
●    Onion Skin com frames anteriores e posteriores configuráveis.
●    Ajustar opacidade de referência e cores de visualização de onion skin.
●    Blend modes, máscaras e opacidade entre tracks internas.
●    Editar Flipbook existente a partir da Timeline.
●    Converter seleção de conteúdos num Flipbook e converter Flipbook em tracks, preservando o resultado.

    8.3 Mini Flipbook / scrub
    A versão 2.1 do produto de referência acrescentou um Flipbook mini que pode ser movido, inclusive para
    uma timeline vertical, com scrub lock e navegação para desenho anterior/seguinte. Para o Studio, isto é
    uma melhoria de segunda fase: painel flutuante compacto, travar frame de referência e navegar entre
    desenhos sem abandonar o Stage.

    8.4 Requisitos de renderização
●    Frame evaluation determinística: frame N deve produzir sempre o mesmo resultado.
●    Cache de frames desenhados e thumbnails; invalidar apenas quando a fonte muda.
●    Onion Skin não deve contaminar exportação nem o render final.
●    A reprodução do Flipbook deve respeitar FPS e hold frames.
●    O editor deve distinguir frame de desenho de frame de exposição.

    9. Composição, máscaras e efeitos
    9.1 Blend modes
    O modo de mistura define como o conteúdo atual combina com os pixels já compostos abaixo.
    Implementar uma primeira biblioteca de blend modes essenciais e ampliar depois. O modo Passthrough
    em grupos deve permitir que os filhos interajam com conteúdo fora do grupo, enquanto o modo isolado
    limita a mistura ao grupo.

    9.2 Masks
●    Clipping mask: limita a visibilidade ao alpha/forma de uma camada de referência.
●    Layer mask: máscara editável independente do conteúdo original.
●    Máscaras devem ser não destrutivas e ligadas ao clip/track correto.
●    Suportar inversão, opacidade e edição da máscara como extensão.

    9.3 Opacity
    Separar opacidade geral do clip da opacidade animada. A opacidade geral atua como fator global aplicado
    ao resultado da curva animada. Não colapsar os dois valores num único campo.

    9.4 Filtros
     Filtro                              Parâmetros mínimos                    Notas

     Gaussian Blur                       Radius/amount                         GPU preferencial; cache por
                                                                               parâmetros.

     Sharpen                             Amount                                Evitar oversharpening e artefactos.

     Noise                               Amount, scale/type quando suportado   Seed determinística para exportação
                                                                               reproduzível.

     HSB                                 Hue, saturation, brightness           Definir espaço de cor e ordem de
                                                                               composição.

     Lens Blur                           Radius e parâmetros de lente          Efeito de custo elevado; opção de
                                         suportados                            preview reduzido.

    Os filtros devem ser não destrutivos, avaliados no frame e animáveis por keyframes/Perform. A lista
    acima segue as categorias documentadas no produto de referência; detalhes de parâmetros devem ser
    definidos no design técnico do motor.

    10. Áudio e vídeo
    10.1 Áudio
●    Importar formatos suportados pelo Android e normalizar para uma representação interna.
●    Exibir waveform ou placeholder enquanto a waveform é gerada.
●    Posicionar, mover, trim, split, duplicar e apagar clips de áudio.
●    Sincronizar áudio com o relógio de reprodução do projeto.
●    Separar áudio de vídeo e colocar em faixa própria sem perder alinhamento.
●    Mute/solo e volume são extensões recomendadas para a primeira versão utilizável.
●    Evitar prometer mixer avançado sem implementação e testes.

    10.2 Vídeo
●    Importar vídeo preservando duração, frame rate e orientação da origem.
●    Thumbnail strip assíncrona; não bloquear a UI durante descodificação.
●    Scrub com preview eficiente; tolerar descodificação aproximada durante arrasto e frame exato quando
     estabiliza.
●    Suportar áudio incorporado e operação Separate audio/video.
●    Gerir vídeos com FPS diferente do projeto através de timebase e política de frame sampling
     documentada.
●    Lidar com ficheiro ausente/corrompido sem fechar a aplicação.

    10.3 Relógio de reprodução
    Áudio deve ser o relógio mestre quando há áudio em reprodução; caso contrário, usar relógio monotónico.
    O Stage e a Timeline devem derivar do mesmo tempo de projeto. Não sincronizar áudio e vídeo com
    timers independentes da interface.

    11. Gestos, toque, caneta e navegação
     Gesto                               Ação pretendida                           Regras de conflito

     Dois dedos arrastar                 Pan na Timeline/Stage/Canvas.             Não iniciar se um gesto de
                                                                                   transformação estiver ativo.

     Pinça                               Zoom temporal/espacial.                   Zoom centrado no ponto entre os
                                                                                   dedos.

     Arrastar Playhead                   Scrub.                                    Prioridade quando o toque começa na
                                                                                   régua/Playhead.

     Arrastar corpo do clip              Mover clip.                               Começar após limiar de movimento;
                                                                                   mostrar preview.

     Arrastar extremidade                Trim.                                     Alvo de toque ampliado para ecrãs
                                                                                   pequenos.

     Dois toques na Timeline             Focar/zoom numa região.                   Não disparar durante edição ativa.

     Três dedos horizontal               Ajustar escala temporal.                  Configuração opcional; não obrigatório
                                                                                   se conflito com sistema.

     Três dedos vertical                 Ajustar altura/escala das faixas.         Configuração opcional.

     Caneta traçar seleção               Multi-select.                             Deve funcionar também com dedo se
                                                                                   preferido.

    Os gestos da referência são desenhados para iPad. No Android, não copiar mecanicamente gestos que
    conflitem com navegação do sistema. Fornecer alternativa por botões, alças e menus acessíveis.

    Caneta digital
●    Suportar stylus com pressão/tilt quando o hardware/API disponibilizar.
●    Separar input de desenho de input de navegação.
●    Permitir configuração: caneta desenha, dedo navega; ou modo alternativo.
●    Não depender de um modelo específico de caneta.

    12. Definições do projeto e exportação
     Definição                                                 Comportamento

     FPS                                                       Taxa do projeto; usada por reprodução, Perform e avaliação
                                                               de keyframes.

     Duração                                                   Duração em frames; pode aumentar sem truncar conteúdo
                                                               automaticamente.

     Playback mode                                             Loop, Ping Pong, One Shot.

     Add keyframe at start                                     Cria keyframe inicial com valor base quando primeiro ponto
                                                               é adicionado depois do frame inicial.

     Stage / canvas                                            Dimensões, enquadramento, área visível e fundo.

     Backstage visibility                                      Controla a visualização de elementos fora da área de Stage,
                                                               sem afetar render final.

     Export                                                    Resolução, FPS, intervalo, formato e áudio; exportação
                                                               assíncrona com progresso.

    Exportação deve utilizar a mesma avaliação temporal e composição da pré-visualização. O resultado não
    pode divergir do Stage por causa de caches ou aproximações de preview.

    13. Arquitetura Android recomendada
    A arquitetura abaixo é uma proposta para o Animation-Studio. Mantém a integração entre pintura e
    animação, em vez de criar um Studio isolado.

     AnimationDocument
     ├─ DocumentModel
     │   ├─ CanvasDefinition
     │   ├─ ColorManagement
     │   ├─ DrawingAssets
     │   ├─ LayerGraph
     ├─ TimelineModel
     │   ├─ TrackTree
     │   ├─ Clips
     │   ├─ SourceRanges
     │   ├─ KeyframeTracks
     ├─ AnimationRuntime
     │   ├─ TimelineClock
     │   ├─ PropertyEvaluator
     │   ├─ EasingEvaluator
     │   ├─ PerformRecorder
     │   ├─ FlipbookPlayer
     ├─ MediaRuntime
     │   ├─ AudioDecoder / AudioMixer
     │   ├─ VideoDecoder
     ├─ Compositor
     │   ├─ LayerCompositor
     │   ├─ MasksAndBlendModes
     │   ├─ EffectsPipeline
     │   ├─ GPUBackend
     ├─ Interaction
     │   ├─ GestureRouter
     │   ├─ SelectionManager
     │   ├─ ToolState
     ├─ Persistence
         ├─ ProjectSerializer
         ├─ IncrementalAutosave
         ├─ UndoRedoJournal

    Tecnologias
     Camada                                              Recomendação

     Aplicação / UI                                      Kotlin; UI existente do projeto deve ser respeitada e
                                                         integrada.

     Estado                                              Estado de documento centralizado, operações transacionais
                                                         e observabilidade.

     Motor crítico                                       C++/NDK apenas onde profiling demonstrar necessidade.

     GPU                                                 Abstração de backend; Vulkan quando suportado e estável,
                                                         fallback OpenGL ES.

     Desenho                                             Reutilizar o motor de brushes, canvas, layers e color system
                                                         já existente.

     Vídeo                                               MediaCodec/MediaExtractor ou stack compatível.

     Áudio                                               AudioTrack/AAudio conforme latência e compatibilidade.

     Persistência                                        Formato versionado, assets referenciados, autosave
                                                         incremental.

    Regra de integração com o projeto existente
●    Antes de criar novos módulos, auditar os módulos, modelos e serviços já existentes no repositório.
●    Reutilizar o modelo de documento e o motor de desenho; não criar uma segunda implementação de
     brushes/layers.

●    O Studio deve abrir o mesmo projeto de pintura e permitir alternar entre Paint e Animation sem perda
     de dados.
●    Não quebrar fluxos atuais de pincel, borracha, camadas, painéis ou ferramentas.
●    Implementar mudanças em commits pequenos, com testes e build Android a cada fase.

    14. Modelo de dados sugerido
     data class AnimationDocument(
         val id: UUID,
         val fps: Int,
         val durationFrames: Long,
         val stage: StageDefinition,
         val tracks: List<TrackNode>,
         val assets: AssetManifest
     )

     sealed interface TrackNode {
         val id: UUID
         val name: String
         val visible: Boolean
         val locked: Boolean
     }

     data class ContentTrack(
         override val id: UUID,
         override val name: String,
         override val visible: Boolean,
         override val locked: Boolean,
         val clips: List<TimelineClip>
     ) : TrackNode

     data class GroupTrack(
         override val id: UUID,
         override val name: String,
         override val visible: Boolean,
         override val locked: Boolean,
         val children: List<TrackNode>,
         val compositeMode: GroupCompositeMode
     ) : TrackNode

     data class TimelineClip(
         val id: UUID,
         val kind: ClipKind,
         val sourceAssetId: UUID,
         val startFrame: Long,
         val sourceInFrame: Long,
         val durationFrames: Long,
         val transform: Transform2D,
         val properties: List<AnimatedProperty>
     )

     data class AnimatedProperty(
         val path: String,
         val type: ValueType,
         val keyframes: List<Keyframe>
     )

     data class Keyframe(
         val id: UUID,
         val frame: Long,
         val value: TypedValue,
         val easing: Easing
     )

    Nota: o código é pseudomodelo Kotlin para orientar a implementação. A estrutura final deve ser adaptada
    ao padrão real do repositório e às classes existentes; não duplicar tipos já implementados.

    15. Regras de edição, Undo/Redo e persistência
●    Toda operação mutável deve passar por uma camada de comandos/ações, não modificar estado
     disperso na UI.

●    Operações compostas (split, group, delete track, trim com ripple) devem ser transacionais.
●    Undo/Redo deve restaurar estrutura, seleção relevante e estado visual quando apropriado.
●    Autosave incremental deve gravar alterações sem bloquear a thread de UI.
●    Recovery deve preservar a última versão consistente e permitir recuperar após encerramento
     inesperado.
●    Guardar IDs estáveis; nunca usar posição na lista como identidade.
●    Formato de projeto versionado com migrações explícitas.
●    Assets importados devem ser copiados ou referenciados com política de acesso persistente; não
     depender de URI temporária.

    16. Desempenho, memória e estabilidade
     Risco                                               Mitigação obrigatória

     Muitas faixas                                       Virtualizar linhas fora do viewport; renderizar apenas o
                                                         intervalo visível.

     Muitos clips                                        Índice temporal por faixa; evitar percorrer todos os clips a
                                                         cada frame.

     Thumbnails                                          Geração assíncrona, cache com limite e cancelamento.

     Scrub de vídeo                                      Preview aproximado durante gesto; frame exato após
                                                         estabilização.

     Filtros pesados                                     Preview em resolução reduzida e pipeline GPU.

     Memória de imagens                                  Texturas sob demanda, descarte LRU e gestão de resolução.

     Reprodução                                          Separar relógio de UI e relógio de render; medir frame drops.

     Autosave                                            Escrita incremental e snapshots periódicos.

     Dispositivos médios                                 Qualidade adaptativa, limite de cache e degradação
                                                         controlada.

    Metas iniciais de engenharia devem ser medidas, não presumidas: UI sem bloqueios perceptíveis, scrub
    responsivo, ausência de crashes em projetos de teste e degradação previsível em hardware limitado.
    Definir números de FPS e memória após profiling em dispositivos reais.

    17. Acessibilidade e qualidade de interação
●    Alvos de toque dimensionados para telemóveis; alças de trim com área maior que o elemento gráfico
     visível.
●    Ações importantes também disponíveis em menus, não apenas por gestos secretos.
●    Estados selecionado, bloqueado, oculto, gravando e erro visualmente distinguíveis.
●    Contraste suficiente e rótulos para controlos sem ícone óbvio.
●    Confirmação para operações destrutivas; Undo acessível.
●    Suporte a teclado físico em tablets como extensão útil.
●    Não usar apenas cor para comunicar estado.

    18. Critérios de aceitação e testes
    ID                                   Teste                           Resultado esperado

    TL-001                               Criar faixa e clip              Clip aparece na faixa correta e persiste
                                                                         após reabrir.

    TL-002                               Mover clip horizontalmente      Start frame muda; duração e conteúdo
                                                                         permanecem.

    TL-003                               Mover clip entre faixas         Hierarquia e ordem visual são
                                                                         atualizadas.

    TL-004                               Trim esquerda/direita           Duração visível muda sem corromper a
                                                                         fonte.

    TL-005                               Split no Playhead               Dois segmentos contíguos; reprodução
                                                                         mantém continuidade.

    TL-006                               Duplicate after                 Cópia independente imediatamente
                                                                         após original.

    TL-007                               Keyframe de posição             Objeto interpola entre dois valores.

    TL-008                               Easing                          Linear/Ease In/Ease Out/Ease In Out
                                                                         produzem curvas corretas.

    TL-009                               Compose transform               Transformação base não altera
                                                                         keyframes.

    TL-010                               Perform recording               Gestos gravam keyframes na taxa FPS
                                                                         do projeto.

    TL-011                               Group / Ungroup                 Resultado visual e temporal permanece
                                                                         idêntico.

    TL-012                               Flipbook + Onion Skin           Frames anteriores/posteriores visíveis
                                                                         apenas no editor.

    TL-013                               Separate audio/video            Áudio mantém sincronização com o
                                                                         vídeo original.

    TL-014                               Loop/Ping Pong/One Shot         Comportamento de reprodução
                                                                         respeita o modo.

    TL-015                               Undo/Redo                       Operações compostas são restauradas
                                                                         integralmente.

    TL-016                               Autosave / recovery             Projeto recuperável após encerramento
                                                                         forçado de teste.

    TL-017                               Projeto com muitas tracks       Scroll e edição não bloqueiam a UI.

    TL-018                               Projeto Paint existente         Abrir em Studio e voltar a Paint sem
                                                                         perda de camadas ou desenhos.

    Testes de regressão obrigatórios
●    Abrir definições de brush e eraser; confirmar que não há crash.
●    Criar, editar e apagar layers no motor de desenho existente.
●    Alternar Paint ↔ Studio repetidamente.
●    Abrir projetos antigos e migrar sem perda.
●    Testar toque, stylus, rotação do ecrã e retomada após background.
●    Executar build de debug e release no CI.

    19. Plano de implementação recomendado
     Fase                                Entregáveis                               Condição para avançar

     0 — Auditoria                       Mapear módulos atuais, modelo de          Relatório de impacto e plano de
                                         documento, motor de desenho, bugs e       integração aprovados.
                                         arquitetura.

     1 — Núcleo temporal                 FPS, duração, Playhead, régua,            Testes TL-001 a TL-004.
                                         scroll/zoom, tracks e clips básicos.

     2 — Edição de clips                 Trim, split, duplicate, fill duration,    Testes TL-005, TL-006, TL-015.
                                         menus e Undo.

     3 — Stage/Compose                   Seleção, bounding box, transformações     Teste de não interferência com
                                         e snapping.                               keyframes.

     4 — Keyframes                       Modelo tipado, lanes, interpolação e      Testes TL-007 e TL-008.
                                         easing.

     5 — Groups/Multi-select             Seleção múltipla, hierarquia,             Teste TL-011.
                                         agrupamento e operações em lote.

     6 — Flipbook                        Tracks internas, frames, holds, Onion     Teste TL-012 e TL-018.
                                         Skin e integração com desenho.

     7 — Perform/Effects                 Gravação, Warp/Distort e filtros          Teste TL-010 e profiling.
                                         animáveis.

     8 — Media                           Importação, áudio, vídeo, waveform,       Teste TL-013.
                                         separação e sincronização.

     9 — Robustez                        Autosave, recovery, export,               Suite completa e CI verde.
                                         acessibilidade, profiling e regressões.

    Não implementar todas as fases num único commit. Cada fase deve compilar, ter testes e preservar o
    funcionamento existente. Não substituir código estável por uma reescrita integral sem necessidade
    demonstrada.

    20. Instruções diretas para o implementador
●    Tratar este PDF como especificação de produto e critérios de aceitação, não como autorização para
     inventar APIs ou presumir módulos.
●    Primeiro inspecionar o repositório Animation-Studio-PAS e identificar linguagem, módulos, estado atual e
     pipeline de build.
●    Produzir um mapa: funcionalidade existente, parcialmente existente, ausente e com bug.
●    Apresentar plano de alteração de ficheiros e dependências antes de reestruturar arquitetura.
●    Reutilizar o motor de desenho e o modelo de documento existentes.
●    Implementar uma funcionalidade real de cada vez; não criar botões sem ação.
●    Não deixar placeholders silenciosos. Se algo não for implementado, indicar claramente como pendente.
●    Adicionar testes unitários para operações temporais e testes de integração para reprodução, Stage e
     persistência.
●    Executar build local/CI e corrigir falhas antes de declarar concluído.
●    Verificar especialmente os fluxos de brush e eraser settings para evitar regressões anteriores.

 21. Glossário
  Termo                                                           Definição

  Stage                                                           Área de pré-visualização/composição do filme.

  Canvas                                                          Área de desenho vinculada a um Drawing ou Flipbook.

  Track                                                           Faixa vertical que contém clips ou grupos.

  Clip / Content                                                  Instância temporal de um recurso visual ou sonoro.

  Playhead                                                        Indicador da posição temporal atual.

  Trim                                                            Alteração dos limites visíveis de um clip.

  Split                                                           Divisão de um clip em dois segmentos.

  Keyframe                                                        Valor de uma propriedade num frame específico.

  Tweening                                                        Cálculo automático de valores entre keyframes.

  Easing                                                          Curva que controla a progressão da interpolação.

  Perform                                                         Gravação de gestos em dados de animação.

  Flipbook                                                        Contentor de animação frame a frame.

  Onion Skin                                                      Visualização de desenhos anteriores/posteriores como
                                                                  referência.

  Blend Mode                                                      Regra de combinação visual entre camadas.

  Passthrough                                                     Composição de grupo que permite mistura com conteúdo
                                                                  externo.

  Autosave                                                        Persistência automática de alterações.

 22. Fontes oficiais e referências
 Fontes consultadas em 21/11/2026. A documentação oficial é usada para confirmar comportamento de
 produto; as recomendações Android e os modelos de dados deste documento são propostas de
 engenharia.
 Procreate Dreams Handbook — Timeline and Modes
 https://help.procreate.com/dreams/handbook/interface-and-gestures/timeline

 Procreate Dreams Handbook — Tracks
 https://help.procreate.com/dreams/handbook/tracks-and-content/tracks

 Procreate Dreams Handbook — Track and Content Options
 https://help.procreate.com/dreams/handbook/tracks-and-content/tracks-and-content-options

 Procreate Dreams Handbook — Content
 https://help.procreate.com/dreams/handbook/tracks-and-content/content

 Procreate Dreams Handbook — Keyframes
 https://help.procreate.com/dreams/handbook/2.1/keyframes-and-performing/keyframes

 Procreate Dreams Handbook — Keyframes and Performing
 https://help.procreate.com/dreams/handbook/keyframes-and-performing

 Procreate Dreams Handbook — Flipbook
 https://help.procreate.com/dreams/handbook/draw-and-paint/flipbook

 Procreate Dreams Handbook — Gestures
 https://help.procreate.com/dreams/handbook/interface-and-gestures/gestures

 Procreate Dreams Handbook — Timeline Settings
 https://help.procreate.com/dreams/handbook/movie-settings/timeline

 Procreate Dreams Handbook — Interface
 https://help.procreate.com/dreams/handbook/2.0/interface-and-gestures/interface

 Procreate Dreams — What's New 2.1
 https://procreate.com/dreams/whats-new

 Procreate Dreams — Product overview
 https://procreate.com/dreams/

 Fim do documento — Animation-Studio / Studio Mode
```
