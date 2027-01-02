# Onde ficámos

Atualizado a 30/12/2026. Lê-se ao começar e atualiza-se ao acabar cada tarefa (skill `continuar`).

## Agora

- **Nuvem dos projetos** (02/01/2027; "guardar na nuvem, fazer backup, sincronização"; "Sim, avança assim" ao Cloudflare R2, 200 MB grátis e 5 GB no Pro): feita e testada numa cópia, no ramo `claude/project-thread-4ly80z` (sai do das contas).
  **Falta do dono**: ativar o R2, o sim a pô-la no servidor verdadeiro, e a regra para quem deixa o Pro. **Falta o telemóvel.** Ver `servidor/NUVEM.md`.
- **Pro com a Polar, em testes** (29/12, só no ramo `pro-testes`; as chaves deram lugar às contas a 30/12): página "Pro", compra dentro da app, versão para a Google Play sem compra. Ecrã e pagamento refeitos no mesmo dia ("Faz bem a tela de checkout, a tela do Pro, o navegador embutido"): a página da loja abre por baixo da barra da app, e a chave ativa-se sozinha depois de pagar. Depois ele pediu-o mais bonito e vivo: montra animada com as ferramentas dos planos. O pagamento completo ainda não se fez com um cartão de testes. Uma ativação a sério na loja de testes, já libertada. As ferramentas do Pro estão fechadas para quem não o tem (29/12, "Sim, bloqueia essas ferramentas para quem não tem Pro"): ossos, malha, distância da câmara, 3D, editor de vídeo, voz e boca, GIF e fundo transparente. Os pincéis saíram da montra. **Falta o telemóvel.**
- **Programas da ArtCraft** (29/12; o dono: "Vê o effectcraft", "Vê também outros softwares da Artcraft"): estudados só pelo que fazem, sem copiar código. Para o editor: ajustes de cor pela ordem do FilmCraft (temperatura, exposição, contraste, luzes, sombras), aspetos com intensidade, curvas, vinheta; efeitos por categoria com keyframes; camada de ajuste. Depois: EQ, limitador e tirar ruído no som; pintar por cima do 3D com máscaras (TextureCraft); formas que se transformam (AniCraft).
- **Editor de fotos** (30/12): setor à parte, feito: retocar, cortar e endireitar, camadas, filtros, efeitos, textos, formas, PNG/JPG e cinco lições. Vai no próximo APK, com o editor de voz. **Falta o telemóvel.**
- **Gravador e editor de voz no editor de vídeo** (30/12; "para os áudios não saírem muito distorcidos, muito podres"): a voz gravada entra já limpa; mesa de som com 20 vozes, limpeza, equalizar, tom, efeitos e cortar pausas; 28 efeitos sonoros; três lições. **Falta o telemóvel**, sobretudo o ruído do microfone verdadeiro.
- **Passagem entre setores refeita** (30/12; "não gostei daquelas transições", "cada setor não precisa ter cor própria"): obturador ao contrário, do meio do ecrã, e um só azul.
- **Amostras dos efeitos e passagens** (30/12; "pouco nítidas", nas fotos e no vídeo): feitas a partir de uma imagem de perto.
- **A seguir, por ordem do dono**, os três pedidos de 30/12:
  - **Boneco peça por peça** ("o mesmo sistema que os outros aplicativos fazem, que é separar peça por peça em camadas diferentes"): cada parte na sua camada, importar PNG transparentes (um por peça), eixo de cada peça, presas ao osso, desenhos que se trocam (mãos, bocas). Pesquisar antes de fazer.
  - **Setor Desenho** (ilustração): mais definições de camadas e mais ferramentas de desenho.
  - **Réguas, todos os tipos** ("esquecemos de uma coisa muito importante"): reta, paralelas, círculo e elipse, curva, simetria e perspetiva com 1, 2 e 3 pontos; servem também ao flipbook.
- **Contas e planos** (30/12; "começa já"; "não queremos usar códigos que qualquer um pode pegar"; "tudo feito no servidor"; "e também login com o Google"; 31/12: "E-mail e senha"): **Supabase**, sem chaves nem códigos: o Pro é da conta.
  Feito no ramo `claude/project-thread-pju1ts` (sai de `pro-testes` com o `claude4-cpp` junto): entrar com email e senha ou com o Google, criar conta e confirmar o email, recuperar a senha (código ou link do email), sessão permanente, autorização assinada pelo servidor e conferida em C++ (Ed25519 nosso),
  ecrãs sem chaves e **sem nada de "aparelho"**, recibos, sair, apagar a conta; ataques do lado da app nos testes. O servidor está em `servidor/` (ver `servidor/LEIA-ME.md`).
  **Falta do dono** (no painel do Supabase e na conta Google): o segredo `POLAR_TOKEN`; senha mínima 8 e "Confirm email"; os modelos "Confirm signup" e "Reset password" com `{{ .Token }}`; um SMTP próprio (sem ele só a equipa recebe emails); confirmar que o Google ficou ligado e guardado.
  Servidor no ar (31/12, com o sim do dono, a partir da tarefa do site): função `conta` v3 (reembolsos: perde o Pro; 2 reembolsos = 403 `reembolsos`, com aviso na app) e migração `senhas_ligadas` (tirou o gatilho que apagava as senhas; antes dela nenhuma senha entrava). Ambas guardadas em `servidor/`.
  **Falta o telemóvel**: o Google, os emails e o pagamento a sério nunca correram de ponta a ponta. O Polar não tem Pix: só com um segundo serviço de pagamentos.

- **Editor de vídeo refeito** (29/12; o dono: "Isso não é editor de animação, é editor de vídeo"): galeria primeiro, ferramentas com nome, Formato, Fundo, Velocidade e Sobrepor lá dentro, resolução e FPS ao exportar.
  Também feitos: filtros de cor e ajustes, ferramentas por famílias numa fila só, e o ecrã a virar com o telemóvel (só no editor).
  A seguir aqui: efeitos e transições novas, camada de ajuste, máscaras. **Falta o telemóvel.**
- **Setor 3D, primeira fase** (29/12; "é mesmo outro compartimento do Animation Studio", e "Depende de ti" sobre qual começar): separadores "Animação | 3D" nos projetos, modelar, guardar, exportar GLB e
  levar para uma animação. Três lições no fim da lista. **Nada disto foi visto no telemóvel.**
- **Pedido grande de 29/12**: "Faz-me bem o 3D… melhor que o Prisma 3D", e o ecrã inicial por setores. Por ordem: ecrã inicial (feito), escultura com dez pincéis, simetria, máscara e nova malha
  (feito; medido só no computador), ferramentas de modelar (feito: chanfro com degraus, vários cortes, ponte, dissolver, separar, unir, no chão, fixar, setas nos eixos; falta: faca, repetir, texturas, abrir um GLB para o modificar), animação 3D com keyframes (feito: modo Animar, objetos e câmara, pivô e prender objetos uns aos outros; só visto no computador); depois as fotos no setor de edição.
- **Efeito de Brilho travava a app** (o dono, com a versão instalada). Refazia-se em cada imagem, no ecrã inteiro. Agora guarda-se e só
  se refaz quando algo muda: no computador, parado, de 65 para 6 ms por imagem. **Falta ele confirmar no telemóvel.**
- **Conta-gotas lento, sem lupa** (o dono, no telemóvel). Pintava a folha toda no processador antes de abrir. Agora lê a cor do ecrã que a GPU já tem
  e aguenta mais o tremer do dedo. **Falta ele confirmar.**
- **Frames da linha do tempo estreitos no telemóvel dele** (27 dp, guardados de um aperto com dois dedos). Passam a 34 dp: "só um pouquinho de nada". A
  largura antiga guardada já não conta; a escolhida de novo com dois dedos guarda-se.
- **Vídeos para o YouTube**, narrados pelo AMATCH (`ferramentas/video/`): anúncio, primeira animação, timeline, pincéis, efeitos, Studio, exportar. Todos acabam a pedir inscrição, curtir e comentar; o anúncio já não tem conta-gotas.

## Pedido e ainda por fazer, por ordem

1. Vídeos: o `caixa` ("6 truques pra animar no celular") está feito e marcado, público, por ordem do dono: saíram os dois (29 e 30/12), sem capa (ele não a quer no envio). **Publica-se pelo conector Metricool** (canal do YouTube ligado, fuso de Luanda): só com o sim dele para cada vídeo. O Metricool só aceita vídeos por um endereço público: usa-se o ramo à parte `videos-youtube` (só tem os vídeos; o Metricool faz a cópia dele). **O dos pincéis (gravações `b`) está parado por ordem do dono**: não o fazer até ele dizer.
2. Balde refeito (28/12): não invade a zona do lado nem ao repintar. Falta ver no telemóvel. Câmara com profundidade e gravar por passagens no Studio: feitas, falta ver no telemóvel. Importar um cenário 3D no Studio: feito, e o dono já importou um GLB no telemóvel (28/12). Andar à volta dele com keyframes e a gravar o gesto: feito, falta ele ver. O 3D também se vê no Desenho (flipbook), por trás da folha: feito, falta ele ver. Materiais PBR e sombras do sol (`studio_light.hpp`): feitos, falta ele ver. Desenhos dentro do cenário (`studio_seat.hpp`: tapados pelo que está à frente, com sombra): feito, falta ele ver. A seguir o céu e a luz do próprio cenário. O Prisma (animações, ossos, câmaras) fica para depois, por ordem do dono (`docs/superpowers/specs/2026-12-28-visao-3d.md`).
3. Por ordem (decidido a 29/12; o dono: "façam o melhor", "eu não me meto em nada"): movimentos prontos (andar, correr) para bonecos com ossos.
4. Céu. Máscaras e filtros. Deformar ao gravar o gesto.
5. Arrumar o sistema de importação ("está desorganizado, vamos organizar depois").
6. Mais tarde: importar um GIF animado em quadros (hoje entra só a primeira imagem), miniaturas da fita do Studio com o cenário por trás, opção pixelado nos pincéis, grade, resolução, mais línguas.
7. No fim: tirar o aviso da versão, o medidor de zoom e a bolha "até ao frame N".

## Feito, à espera de o dono experimentar

Malha (29/12; ele mandou vídeos do ToonSquid para estudar): menu da camada > Malha; faz-se automática, em grade ou à mão (contornar, pôr, tirar, cortar); oito pincéis (puxar, empurrar, inchar, encolher, torcer, alisar, repor, prender), keyframes, mais ou menos pontos, por cima dos ossos · FPS à escolha, de 1 a 60, em Novo projeto > Outro · Ossos profissionais (29/12; ele achou os primeiros "medíocres"): IK, FK, esticar, prender a ponta, virar o joelho, limites, mola, força, elástico, copiar e espelhar poses · Modo Boneco (29/12): em Novo projeto, Modo; cada parte do corpo na sua camada e um esqueleto só, botão Animar · Gravar voz (29/12): 3 pontos > Gravar voz; confirmar no telemóvel se fica certa com a imagem · Boca que fala (29/12): menu do som > boca; troca-se à mão na tira · Desenhos do meio (29/12): tocar no frame > Do meio; as linhas ligam-se com o dedo · Som do vídeo importado (o dono disse que não vinha, 28/12): caminho refeito, falta confirmar no telemóvel · "Manter" na camada: cada frame novo começa com o desenho do anterior, e o que se muda num frame não mexe nos de trás · Mover frames como no Kotlin (segurar e arrastar), também para outra camada; "Vários" para escolher uma faixa e copiá-la ou levá-la · Painel das cores maior (268 dp de largo, disco, bolas e faixas maiores; encolhe sozinho num ecrã baixo) · Lupa do conta-gotas (o tempo de segurar escolhe-se em ⋮ → Configurar conta-gotas, de 0,10 a 3,00 s; encostada ao dedo; mira em +; código da cor) · varinha por área, com encher, apagar e inverter · virar na horizontal e na

Frames do cenário 3D na linha do tempo do Desenho (29/12; pedido dele): uma linha com miniaturas e keyframes. Ecrã Novo projeto arrumado (29/12; ele achou-o desorganizado). Falta ver no telemóvel os dois.
vertical no laço · bloquear alpha, "Dentro" e "Por trás" certos também sobre o balde · tutoriais: a primeira lição abre sozinha na primeira vez que se abre a app, e há 51, uma por ferramenta (29/12; os da página de projetos, como pastas e definições, não têm) · deteção da língua (pt, en, es) · vídeo na timeline do Studio · texto, passagens entre cenas, grupos e vários pedaços no Studio · gravar o gesto · exportar GIF e transparente ·
loop por dentro · definições avançadas dos pincéis · tema claro e cores da interface · pastas de projetos.

## O que o dono decidiu

**Vídeos** (28/12)
- Retomados ("faz já os outros vídeos"). No fim, o AMATCH pede sempre para se inscrever no canal, curtir o vídeo e comentar.
- Os próximos são das outras ferramentas, as melhores. Não apresentar o conta-gotas nem o virar (já existem em muitas apps); a varinha pode.

**Rumo**
- "O nosso aplicativo basicamente resume-se nisso: juntar todas as dificuldades de todos os softwares e apresentar como solução."
- Rapidez ao nível do RoughAnimator e nunca travar. Pincéis acima do Procreate. Estudar os outros, nunca copiar: código próprio.
- Dois modos: Desenho (quadro a quadro) e Studio ("suíte completa", como um editor de vídeo).

**Interface**
- Painéis pequenos, baixos e centrados, com leve transparência. Os do pincel abrem ao lado da ferramenta.
- Ícones em vez de palavras a mais. Exceção: o painel das camadas e os menus dela mantêm os nomes escritos.
- Ações dos frames são botões soltos, sem painel nem título. Segurar num frame é para o mover (não para escolher vários), como no Kotlin, e também entre camadas. As miniaturas da timeline ficam.
- Um toque na ferramenta de pincel abre os pincéis; dois abrem as definições deles.
- Teclado, galeria e escolha de som são os do telemóvel, por cima da app.
- A importar ou exportar só se vê o cartão do progresso. No fim fecha-se sozinho, com uma mensagem de 3 segundos.
- As repetições do loop não copiam frames à vista. Nada com "cara de app feito por IA".
- Nunca mostrar nomes de bibliotecas de pincéis, só o do pincel.

**Trabalho**
- Responder sempre em português simples e curto. Ser rápido. Não gastar tokens em agentes de pesquisa.
- Enviar o APK assinado quando compilar. Não encher a conversa de fotografias.
- Não fazer pull request sem ele pedir.

**Vídeos**
- Narração em português do Brasil, meio formal e meio informal. O apresentador é sempre o AMATCH, um homem ("Personagem
  homem, fique na memória tá!"), que mostra a app, as ferramentas e como se usam.
- Só o ecrã verdadeiro da app. Não prometer o que ela não faz, nem dizer que está numa loja. Não dizer que mais nenhum app tem: "é só nós mostrar".
- Mostrar sobretudo timeline, camadas e frames; saltar o que qualquer app já tem (virar na horizontal, etc.).
- Voz fixa do AMATCH: "Otto de La Luna", na ElevenLabs ("Gostei da voz") (`ferramentas/video/LEIAME.md`). A do Gojo não se clona.

## Medido no telemóvel dele

Redmi A5, 1 traço liso, 7 de pincel e 1 balde: 52 a 65 fps, pior 26 a 52 ms, GPU 10 a 20 ms. Nada depois disso foi medido.
Três testes falham há muito e não estão no CI: `studio_dabs_test`, `studio_geom_test`, `studio_ink_test`.
