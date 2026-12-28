# Modo Studio + Hybrid Animation Engine

> Texto extraído do PDF original do dono do projeto (Modo_Studio_Especificacao_Completa_1.pdf), sem alterar o conteúdo.
> Nota acrescentada em 28/12/2026: onde o PDF falar em Kotlin, Compose ou noutro repositório, vale a regra atual do dono (app 100% C++, ver `CLAUDE.md`).

```text
    MODO STUDIO + HYBRID ANIMATION ENGINE
      Especificação Técnica Completa · Detecção Automática de Animação · Funcionalidades
                                          Avançadas

1. Novo Modo do App — Modo Studio
O que é: É um modo do Animation Studio que inclui ferramentas profissionais de animação e todas as
ferramentas do modo normal.

Ferramentas exclusivas do Modo Studio:
  • 1. Grade totalmente customizável
  • 2. Câmera 3D tipo prisma 3D
  • 3. Céu 3D (dia ou noite) tipo prisma 3D
  • 4. Ferramenta de seleção avançada (detalhes a definir)
  • 5. IK, Bones e Rigging Avançado

Detalhes do sistema de Rigging Avançado:
  • Rig direto na animação frame a frame: o utilizador não precisa desenhar peça por peça para poder riggar.
  Pode fazer o rig diretamente sobre a animação frame a frame e misturar tipos de animação.
  • Sem obrigação de escolher modo: o sistema observa o que o utilizador está a fazer e classifica o layer em
  tempo real.
  • Detecção automática: o sistema identifica se a animação é Tradicional, Rigged ou Híbrida (rig +
  tradicional).
  • Se for tradicional com rig (híbrida), o sistema detecta onde o utilizador rigou. O utilizador é livre de criar rigs
  ou bones em qualquer tipo de animação.

2. Funcionalidades Novas do App
  1. Login com Google
Autenticação rápida e segura via conta Google.

  2. Onboarding (primeiro contacto)
Após o login: escolha de idioma → tutorial guia interativo.

  3. Janela de referência
Painel dedicado para imagens de referência durante o desenho.

  4. Definições avançadas dos pincéis
Controlo fino de pressão, opacidade, textura e comportamento.

  5. Organização avançada da interface
Customização da cor do app + customização do fundo da tela Home.

  6. Importação e exportação de pincéis
Partilha de presets de pincéis entre dispositivos e utilizadores.

  7. Suporte a QR Code de pincéis
Importação de pincéis via QR Code de outros apps, com decodificação e integração automática.

  8. Zoom até 800%

Nível de zoom elevado para trabalho de detalhe preciso.

  9. Ferramenta Laço Avançada
Transformações: normal (escala), por perspectiva e por malha. A ferramenta base permite: mover área, copiar,
colar, flip horizontal e flip vertical.

  10. Transições suaves
Timeline e barra de ferramentas movem-se de forma natural (segurar → arrastar → soltar). Sem movimentos
bruscos.

3. Sistema de Detecção Automática — Hybrid Animation Engine (Mobile)
Detectar automaticamente, em tempo real e sem intervenção do utilizador, o tipo de animação de cada layer,
classificando-o em um dos três estados: Traditional, Rigged ou Hybrid. A detecção deve ser leve, precisa e
fornecer feedback visual imediato, respeitando as limitações de performance de dispositivos móveis.

3.1 Estados Possíveis

         Estado                                                 Definição Oficial

Traditional              Layer sem nenhuma hierarquia de bones ativa

                         Layer com hierarquia de bones + uso predominante de deformação por bones/mesh (≥ 85% dos
Rigged
                         frames)

                         Layer com hierarquia de bones presente, porém com uso misto de desenho frame-a-frame e
Hybrid
                         deformação por bones

3.2 Dados Observados pelo Sistema
   1. Existência de boneHierarchy (lista de bones)
   2. Quantidade de frames que possuem bonePose ou meshDeformation
   3. Total de frames do layer
   4. Se os bones estão aplicados em todo o desenho ou apenas em regiões específicas
   5. Se o utilizador criou desenhos novos (frame-a-frame) após a existência de bones
   6. Se a mesh de deformação está ativa

3.3 Algoritmo de Detecção
  FUNÇÃO DetectMode(layer):

  // 1. Verificação básica
  SE layer.boneHierarchy está vazia OU layer.boneHierarchy.count == 0:
  RETORNA "Traditional"

  // 2. Cálculo de uso de bones
  framesWithBones = contar frames onde (bonePose != null OU meshDeformation != null)
  totalFrames = layer.frames.count
  usageRatio = framesWithBones / totalFrames

  // 3. Classificação principal
  SE usageRatio >= 0.85:
  RETORNA "Rigged"

  SE usageRatio > 0:
  RETORNA "Hybrid"

  // Bones existem mas nunca foram usados
  RETORNA "Traditional"

3.4 Regras de Refinamento (Mobile)
                                    Situação                                                 Resultado Forçado

Bones criados apenas em uma região do desenho (ex: só braço)                        Hybrid

Utilizador desenha um frame completamente novo após ter bones                       Hybrid

Todos os frames compartilham a mesma estrutura de bones e só mudam pose             Rigged

Bones existem mas nenhum keyframe de bone foi criado                                Traditional

Utilizador apaga todos os bones                                                     Traditional

usageRatio entre 0.01 e 0.84                                                           Hybrid

3.5 Momentos em que a Detecção é Executada
A detecção não corre o tempo todo. É disparada apenas nos seguintes eventos (otimização mobile):

    • Criação do primeiro bone
    • Exclusão do último bone
    • Adição ou remoção de keyframe de bone/mesh
    • Criação de um novo desenho frame-a-frame em layer que já possui bones
    • Colagem de conteúdo
    • Abertura do projeto (cálculo inicial)
    • Mudança de frame atual (apenas se necessário)
A análise é executada em background thread / isolate para não impactar o desenho em tempo real.

3.6 Performance (Requisitos Mobile)
    • Tempo máximo de execução da detecção: < 8 ms
    • Não bloqueia a thread principal de desenho
    • Só analisa o layer ativo + layers visíveis
    • Cache do último resultado por layer (só recalcula quando os dados relevantes mudam)

3.7 Feedback Visual ao Utilizador
                Evento                                                       Feedback

Mudança Traditional → Hybrid            Badge muda de verde para azul + micro-animação + vibração leve

Mudança para Rigged                     Badge muda para roxo

Volta para Traditional                  Badge volta para verde

Toque no badge                          Tooltip curto: “Hybrid – Bones no braço esquerdo”

Badges de cor: Verde = Traditional · Azul = Hybrid · Roxo = Rigged
Os badges aparecem ao lado do nome do layer na timeline compacta e no painel de layers.

3.8 Override Manual
O utilizador pode forçar o modo manualmente através de toque longo no badge do layer → menu:

    • Forçar Traditional
    • Forçar Rigged
    • Forçar Hybrid
    • Voltar para Detecção Automática
Quando o modo é forçado, o sistema respeita a escolha do utilizador até que ele volte para “Detecção
Automática”.

3.9 Estrutura de Dados (Resumo)
  interface LayerDetectionData {
  mode: "traditional" | "rigged" | "hybrid";
  isManualOverride: boolean;
  usageRatio: number; // 0.0 a 1.0
  hasBones: boolean;
  lastCalculatedAt: number; // timestamp
  boneRegions?: string[]; // ex: ["arm_l", "leg_r"]
  }

3.10 Critérios de Aceite
  • A detecção deve classificar corretamente os três estados em 100% dos casos de uso definidos
  • Mudança de modo deve ser refletida visualmente em menos de 100 ms após a ação do utilizador
  • O sistema nunca deve travar ou atrasar o desenho com caneta
  • Deve funcionar offline e com projetos grandes (200+ frames)

         Documento consolidado a partir das notas manuscritas e especificação técnica · Hybrid Animation Engine (Mobile)

 Próximos passos sugeridos: interação com IK/FK · Detecção de regiões específicas · Implementação detalhada · Timeline Mobile +
                                                            gestos
```
