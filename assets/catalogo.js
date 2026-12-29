/* Textos das apps (PT e EN). Descrevem o que já existe no código; muda à vontade. */
window.CATALOGO = [
  {
    id: "animation-studio",
    categoria: "criatividade",
    linguas: "Português, English, Español",
    novidades: {
      pt: ["Malha para deformar desenhos, com oito pincéis próprios", "Ossos com IK, molas e poses espelhadas", "Modo Boneco: cada parte do corpo numa camada", "Gravar voz e boca que fala"],
      en: ["Mesh to deform drawings, with eight dedicated brushes", "Bones with IK, springs and mirrored poses", "Puppet mode: each body part on its own layer", "Voice recording and talking mouth"]
    },
    nome: "Animation Studio",
    cor: "#FF8A4C",
    icone: '<svg viewBox="0 0 64 64" aria-hidden="true"><rect width="64" height="64" rx="15" fill="#FF8A4C"/><rect x="13" y="17" width="26" height="30" rx="4" fill="#0C1220" opacity=".25"/><rect x="18" y="14" width="26" height="30" rx="4" fill="#0C1220" opacity=".45"/><rect x="23" y="11" width="28" height="34" rx="4" fill="#FFF4EC"/><path d="M29 36c4-9 9-14 16-15" stroke="#0C1220" stroke-width="3.2" fill="none" stroke-linecap="round"/><circle cx="45" cy="21" r="3" fill="#0C1220"/><rect x="18" y="50" width="28" height="4" rx="2" fill="#0C1220" opacity=".55"/></svg>',
    resumo: {
      pt: "Animação 2D quadro a quadro no telemóvel, sem computador.",
      en: "Frame-by-frame 2D animation on your phone, no computer needed."
    },
    sobre: {
      pt: "Um estúdio de animação 2D feito de raiz em C++ para Android. Desenhas direto na folha, organizas tudo na linha do tempo e exportas o teu filme sem sair do telemóvel. Funciona sem internet.",
      en: "A 2D animation studio built from scratch in C++ for Android. Draw straight on the sheet, arrange everything on the timeline and export your film without leaving your phone. Works offline."
    },
    funcoes: {
      pt: [
        "Desenho quadro a quadro com camadas, linha do tempo e papel vegetal",
        "Pincéis, balde que não vaza, laço e varinha mágica",
        "Ossos e malha para animar bonecos",
        "Modo Studio: faixas com desenho, vídeo, som e câmara",
        "Exporta em MP4, GIF, PNG ou como projeto",
        "51 tutoriais dentro da app, em português, inglês e espanhol"
      ],
      en: [
        "Frame-by-frame drawing with layers, timeline and onion skin",
        "Brushes, a fill bucket that doesn't leak, lasso and magic wand",
        "Bones and mesh to animate characters",
        "Studio mode: tracks with drawings, video, sound and camera",
        "Export to MP4, GIF, PNG or as a project",
        "51 built-in tutorials, in Portuguese, English and Spanish"
      ]
    }
  },
  {
    id: "amatch-studio-code",
    categoria: "programacao",
    linguas: "Português",
    nome: "AMATCH Studio Code",
    cor: "#3FD6A2",
    icone: '<svg viewBox="0 0 64 64" aria-hidden="true"><rect width="64" height="64" rx="15" fill="#1C263B"/><rect x=".75" y=".75" width="62.5" height="62.5" rx="14.25" fill="none" stroke="#2C3A57" stroke-width="1.5"/><path d="M19 47 31 16h2l12 31" stroke="#E8ECF4" stroke-width="5" fill="none" stroke-linejoin="round" stroke-linecap="round"/><rect x="24" y="35" width="16" height="4.5" rx="1" fill="#FF8A4C"/></svg>',
    resumo: {
      pt: "Programa em C, C++, Java e Kotlin e gera o APK no próprio telemóvel.",
      en: "Code in C, C++, Java and Kotlin and build the APK on the phone itself."
    },
    sobre: {
      pt: "Um ambiente de programação Android que corre no telemóvel. Prepara as ferramentas de compilação, cria projetos a partir de modelos, compila, gera o APK e instala-o, tudo no aparelho.",
      en: "An Android development environment that runs on the phone. It sets up the build tools, creates projects from templates, compiles, builds the APK and installs it, all on the device."
    },
    funcoes: {
      pt: [
        "Editor próprio com realce de cerca de 27 linguagens e sete temas",
        "Abas, localizar e substituir, desfazer e refazer",
        "Terminal com várias sessões",
        "Compila e gera o APK no telemóvel, e instala-o",
        "Assistente de IA que pede a tua aprovação antes de escrever ou executar"
      ],
      en: [
        "Its own editor with highlighting for about 27 languages and seven themes",
        "Tabs, find and replace, undo and redo",
        "Terminal with several sessions",
        "Compiles and builds the APK on the phone, then installs it",
        "AI assistant that asks for your approval before writing or running anything"
      ]
    },
    nota: {
      pt: "Algumas funções de IA (pesquisa na web, transcrição) usam a tua própria chave do fornecedor de IA.",
      en: "Some AI features (web search, transcription) use your own AI provider key."
    }
  },
  {
    id: "civil-calc",
    categoria: "produtividade",
    linguas: "Português",
    nome: "Civil CalcApp",
    cor: "#FFCB57",
    icone: '<svg viewBox="0 0 64 64" aria-hidden="true"><rect width="64" height="64" rx="15" fill="#FFCB57"/><g fill="#0C1220"><rect x="12" y="38" width="18" height="8" rx="1.5"/><rect x="33" y="38" width="19" height="8" rx="1.5"/><rect x="12" y="28" width="9" height="8" rx="1.5"/><rect x="23" y="28" width="18" height="8" rx="1.5"/><rect x="43" y="28" width="9" height="8" rx="1.5"/></g><path d="M18 21h28M18 15h16" stroke="#0C1220" stroke-width="3" stroke-linecap="round" opacity=".6"/></svg>',
    resumo: {
      pt: "Contas de obra no bolso: blocos, tijolos e orçamentos.",
      en: "Building-site maths in your pocket: blocks, bricks and quotes."
    },
    sobre: {
      pt: "Uma app de apoio à construção civil. Calcula a alvenaria de uma parede, monta o orçamento e entrega-o em PDF ao cliente.",
      en: "A helper app for construction work. It works out the masonry for a wall, builds the quote and hands it to the client as a PDF."
    },
    funcoes: {
      pt: [
        "Calculadora de alvenaria para blocos e tijolos",
        "Orçamentos com exportação para PDF",
        "Procura lojas de materiais de construção no mapa"
      ],
      en: [
        "Masonry calculator for blocks and bricks",
        "Quotes exported to PDF",
        "Finds building-supply shops on the map"
      ]
    },
    nota: {
      pt: "Versão gratuita com anúncios.",
      en: "Free version with ads."
    }
  }
];
