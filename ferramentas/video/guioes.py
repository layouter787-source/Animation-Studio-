# Cada cena: fala, o que se vê, título, pose. ver: 'amatch' (ele em grande), 'filme', ou (gravação, início, fim, recorte)
V={}
V['anuncio']=[
 ("Dá pra criar um desenho animado só com o celular?",'amatch',"Desenho animado *só no celular?*",'think',0x3D55B8),
 ("Dá, sim! Dá só uma olhada nisso.",'pulo',"*Dá sim!*",'show',0xFF7A4D),
 ("Esse bichinho aqui tem só doze desenhos. Doze!",'filme',"Só *12 desenhos*",None,0),
 ("Oi, eu sou o AMATCH, e esse é o Animation Studio.",'amatch',"*Animation Studio*",'wave',0x2F8F7A),
 ("Você desenha com o dedo ou com a caneta touch, como se fosse no papel.",('1desenha',0,1),"Dedo *ou caneta touch*",'point',0x3D55B8),
 ("Aí cria o próximo quadro, e a sombra do anterior te mostra onde mexer.",('2frames',0,1),"Quadro *a quadro*",'point',0x5A3FA8),
 ("Pra pintar, é só arrastar a cor pra dentro. Pronto, tá pintado!",('3cor',0,1),"Arrasta *a cor*",'thumb',0x2F8F7A),
 ("Tem pincel de grama, de nuvem, de estrela, e até uma lua cheia de crateras.",('4cenario',0,1),"Pincéis *com vida*",'pen',0xD9573A),
 ("Tem varinha mágica, que marca a área com um toque.",('8varinha',0,1),"*Varinha* mágica",'point',0x5A3FA8),
 ("Depois é só apertar o play, e o seu desenho ganha vida.",('5play',0,1),"Aperta *o play*",'show',0x2F8F7A),
 ("No final, você exporta em vídeo ou em GIF, e mostra pra todo mundo!",'filme',"Vídeo *ou GIF*",None,0),
 ("Animation Studio. Desenha, anima e compartilha. Se inscreve no canal, curte o vídeo, e comenta aqui o que você quer animar!",'fim',"",'wave',0x3D55B8)]
V['primeira-animacao']=[
 ("Hoje você vai fazer a sua primeira animação. E eu prometo: é mais fácil do que parece.",'amatch',"Sua *primeira* animação",'wave',0x3D55B8),
 ("Eu sou o AMATCH, e o resultado vai ser esse aqui: um bichinho que pula sem parar.",'filme',"Vamos *fazer isso*",None,0),
 ("Passo um. Escolhe o pincel e desenha o personagem. Começa simples: um corpo, dois olhos e um sorriso.",('1desenha',0,1),"1. *Desenha*",'pen',0x5A3FA8),
 ("Passo dois. Toca no botão de mais, pra criar um quadro novo.",('2frames',0,.13),"2. *Quadro novo*",'point',0x2F8F7A),
 ("Tá vendo essa sombra rosa? É o desenho anterior. Ela serve de guia: você desenha de novo, mudando só um pouquinho.",('2frames',.13,.62),"A *sombra* é o guia",'point',0x2F8F7A),
 ("E a dica de ouro: antes de pular, ele se abaixa. Na subida, ele estica. Quando cai, amassa. É isso que dá peso e graça.",'pulo',"*Amassa* e *estica*",'show',0xFF7A4D),
 ("Repete até ter doze quadros. Parece muito, mas é rapidinho.",('2frames',.62,1),"*12* quadros",'thumb',0x3D55B8),
 ("Passo três. Pega a cor lá em cima e arrasta pra dentro do desenho. Ela preenche tudo sozinha.",('3cor',0,1),"3. *Arrasta a cor*",'point',0x5A3FA8),
 ("Passo quatro. Na camada de cenário, pinta o céu, a grama, e o que mais você quiser.",('4cenario',0,1),"4. *Cenário*",'pen',0xD9573A),
 ("E agora, o momento mais legal: aperta o play!",('5play',0,1),"5. *Play!*",'show',0x2F8F7A),
 ("Olha aí! Você acabou de dar vida a um desenho.",'filme',"*Ganhou vida!*",None,0),
 ("Agora é com você. Faz o seu, e comenta aqui o que você animou! Curte o vídeo, se inscreve no canal, e até a próxima!",'fim',"",'wave',0x3D55B8)]
V['ferramentas']=[
 ("Três ferramentas do Animation Studio que vão te economizar muito tempo. A última é a minha favorita.",'amatch',"*3* ferramentas que *poupam tempo*",'show',0x5A3FA8),
 ("Número um: o conta-gotas.",'amatch',"1. *Conta-gotas*",'pen',0x3D55B8),
 ("Sabe quando você quer usar de novo uma cor que já tá no desenho? Segura o dedo em cima dela.",('7contagotas',0,.55),"Segura *o dedo*",'point',0x3D55B8),
 ("Aparece essa lupa, com a mira bem no meio. Você arrasta até a cor certinha e solta. Já é sua!",('7contagotas',.55,1),"Mira, solta, *é sua*",'thumb',0x3D55B8),
 ("Número dois: a varinha mágica.",'amatch',"2. *Varinha mágica*",'point',0x2F8F7A),
 ("Você abre o laço, escolhe a varinha e toca numa área. Ela marca tudo aquilo, sem você contornar nada.",('8varinha',0,.68),"Um toque *marca a área*",'point',0x2F8F7A),
 ("Aí é só tocar no balde, e a área inteira muda de cor.",('8varinha',.68,1),"E *enche de cor*",'thumb',0x2F8F7A),
 ("E número três, a minha favorita: virar.",'amatch',"3. *Virar*",'show',0xD9573A),
 ("Desenhou um olho direito lindo, e agora tem que fazer o esquerdo igualzinho? Calma, não precisa.",('10virar',0,.46),"Desenha *um olho só*",'think',0xD9573A),
 ("Seleciona, copia, cola e toca em virar. Depois é só levar pro lugar. Dois olhos iguais, com o trabalho de um!",('10virar',.46,1),"Copia, cola e *vira*",'point',0xD9573A),
 ("Qual delas você vai usar primeiro? Me conta nos comentários, e se inscreve pra não perder a próxima dica!",'fim',"",'wave',0x3D55B8)]

V['timeline']=[
 ("Olha esse passarinho. Ele tem só quatro desenhos, e voa a cena inteira!",'voo',"Só *4 desenhos*",None,0),
 ("Eu sou o AMATCH. Hoje eu vou te mostrar a timeline do Animation Studio: as camadas, os loops e os frames.",'amatch',"A *timeline* que trabalha por você",'wave',0x3D55B8),
 ("Primeiro, uma camada nova. Asa em cima, asa no meio, asa embaixo, e no meio de novo. Quatro desenhos, e pronto.",('u1loop',0,1),"Camada *nova*",'pen',0x5A3FA8),
 ("Agora vem a mágica: toca no nome da camada e liga o loop.",('u2ligar',0,.46),"Liga *o loop*",'point',0x2F8F7A),
 ("Os quatro desenhos se repetem sozinhos, até o fim da animação. Ou só o número de vezes que você escolher.",('u2ligar',.46,.74),"Repete *sozinho*",'show',0x2F8F7A),
 ("E repara: cada camada tem o seu próprio tempo. O passarinho tem quatro frames, o bichinho tem doze, e um não mexe no outro.",('u2ligar',.74,1),"Cada camada, *o seu tempo*",'show',0x3D55B8),
 ("Agora, vários frames de uma vez. Segura o dedo num frame e arrasta. Olha aí: doze escolhidos.",('u3varios',0,1),"*Vários frames* de uma vez",'point',0xD9573A),
 ("Aí é só puxar pro final, e cai uma cópia inteira. Doze frames viraram vinte e quatro, sem redesenhar nada!",('u4copia',0,.5),"Arrasta e *copia*",'thumb',0xD9573A),
 ("E o passarinho? Ninguém tocou nele! O loop se esticou sozinho até o novo final.",('u4copia',.5,1),"O loop *acompanha*",'think',0x2F8F7A),
 ("Quer que ele atravesse a tela? Abre o movimento da camada, marca onde ele começa, e depois onde ele termina.",('u5mover',0,.62),"Começo *e fim*",'point',0x5A3FA8),
 ("E lá vai ele, batendo as asas sem parar.",('u5mover',.62,1),"O loop *voa*",'show',0x5A3FA8),
 ("E pra fechar, a câmera ao vivo. Toca no botão vermelho, abre os dois dedos, e ela grava o seu gesto na hora.",('u6camara',0,.64),"Câmera *ao vivo*",'point',0x3D55B8),
 ("Junta tudo, e olha o resultado: poucos desenhos, e uma cena cheia de vida.",'voo',"*Cheia de vida*",None,0),
 ("Desenha menos, anima mais. Se inscreve no canal, curte o vídeo, e comenta: o que você vai colocar em loop primeiro?",'fim',"",'wave',0x3D55B8)]

V['pinceis']=[
 ("E se, com um traço só, você desenhasse fogo?",'amatch',"Um traço *de fogo?*",'think',0xD9573A),
 ("Olha isso. Passou o dedo ou a caneta, nasceu o fogo. Laranja, azul, da cor que você quiser!",('p1fogo',0,1),"Passou, *nasceu*",'show',0xD9573A),
 ("Eu sou o AMATCH, e hoje a gente vai conhecer os pincéis do Animation Studio.",'amatch',"Os *pincéis*",'wave',0x3D55B8),
 ("Abre a biblioteca. Tem lápis, tinta, aquarela, mangá, natureza, luz, céu. E cada pincel já mostra como o traço fica.",('p2livros',0,1),"A *biblioteca*",'point',0x5A3FA8),
 ("Quer uma floresta? Um traço de pinheiros lá no fundo, outro mais perto, um pouco de grama, uns pássaros, e pronto.",('p3mata',0,1),"Uma *floresta*",'pen',0x2F8F7A),
 ("E no céu? A lua já vem com crateras. As estrelas, você vai tocando. E a nuvem sai fofinha, com luz e sombra.",('p4ceu',0,1),"Lua, estrelas *e nuvens*",'show',0x3D55B8),
 ("Precisa de uma tempestade? O raio já nasce com os ramos. É só puxar pra baixo!",('p5raio',0,1),"*Raio!*",'point',0x5A3FA8),
 ("E dá pra deixar do seu jeito. Dois toques no pincel, e você muda o tamanho, a opacidade e a suavização. Nas avançadas, ajusta até as pontas do traço.",('p6meu',0,1),"Do *seu jeito*",'thumb',0x2F8F7A),
 ("Qual pincel você vai testar primeiro? Me conta nos comentários! Curte o vídeo, se inscreve no canal, e até a próxima!",'fim',"",'wave',0x3D55B8)]
V['efeitos']=[
 ("Quer fazer o seu desenho brilhar? Vem comigo.",'amatch',"Faz o desenho *brilhar*",'think',0x5A3FA8),
 ("Eu sou o AMATCH, e hoje é dia de efeitos nas camadas do Animation Studio.",'amatch',"*Efeitos* nas camadas",'wave',0x3D55B8),
 ("Toca no nome da camada, e depois em Efeitos.",('e1abre',0,1),"Toca *no nome*",'point',0x3D55B8),
 ("Liga o brilho. Você escolhe o tamanho, a força, e até a cor da luz.",('e2brilho',0,1),"Efeito *de brilho*",'show',0x2F8F7A),
 ("Agora, a sombra. Numa camada nova, pinta por cima, sem cuidado nenhum. Liga a máscara de corte, e ela fica só dentro do desenho.",('e3corte',0,1),"Máscara *de corte*",'pen',0xD9573A),
 ("No modo de mistura, escolhe Multiplicar. Pronto: virou sombra de verdade.",('e4mistura',0,1),"*Multiplicar*",'thumb',0xD9573A),
 ("E o bloquear alfa? Você risca à vontade, e a tinta só pega onde já tem desenho.",('e5alfa',0,1),"Só pinta *por dentro*",'pen',0x5A3FA8),
 ("Esse aqui é divertido: o efeito pixel. Seu desenho vira videogame antigo!",('e6pixel',0,1),"Efeito *pixel*",'show',0x2F8F7A),
 ("E o melhor: o efeito vale pra animação inteira. Não precisa repetir em cada quadro.",('e7tudo',0,1),"Vale *pra tudo*",'show',0x3D55B8),
 ("Qual efeito combina com o seu personagem? Comenta aqui embaixo! Curte o vídeo, se inscreve no canal, e até a próxima!",'fim',"",'wave',0x3D55B8)]
V['studio']=[
 ("Uma animação é legal. Mas e um filme inteiro?",'amatch',"E um *filme inteiro?*",'think',0x3D55B8),
 ("Eu sou o AMATCH, e esse é o modo Studio.",'amatch',"O modo *Studio*",'wave',0x5A3FA8),
 ("Um toque, e a sua animação vira um pedaço de filme.",('s1entra',0,1),"Vira *filme*",'point',0x5A3FA8),
 ("Aqui você corta, puxa a ponta pra encurtar, e duplica. Tudo com o dedo.",('s2corta',0,1),"Corta *e duplica*",'point',0xD9573A),
 ("No botão de mais, entra outra animação, uma imagem, um vídeo ou um som.",('s3mais',0,1),"Junta *de tudo*",'show',0x2F8F7A),
 ("Esse passarinho eu fiz à parte. Sobe ele de faixa, e ele aparece por cima da cena.",('s5sobe',0,1),"Por cima *da cena*",'thumb',0x3D55B8),
 ("Quer que ele voe? Arrasta no começo, arrasta no fim, e o caminho se faz sozinho.",('s6move',0,1),"Começo *e fim*",'point',0x5A3FA8),
 ("Ou então toca no botão vermelho e leva ele com o dedo. O Studio grava o seu gesto!",('s7grava',0,1),"Grava *o gesto*",'pen',0xD9573A),
 ("Que filme você vai montar? Me conta nos comentários! Curte o vídeo, se inscreve no canal, e até a próxima!",'fim',"",'wave',0x3D55B8)]
V['titulos']=[
 ("O seu filme ainda não tem um título?",'amatch',"E o *título?*",'think',0x5A3FA8),
 ("Eu sou o AMATCH, e hoje é dia de textos e passagens no modo Studio.",'amatch',"Textos *e passagens*",'wave',0x3D55B8),
 ("Toca no mais, escolhe Texto, e escreve. Ele aparece no filme na hora!",('w1escreve',0,1),"Escreve *no filme*",'point',0x5A3FA8),
 ("Escolhe a cor, deixa a letra mais forte, e liga o contorno, pra ler bem em qualquer fundo.",('w2aspeto',0,1),"Cor *e contorno*",'pen',0xD9573A),
 ("E olha que legal: um toque, e o título se escreve sozinho, letra a letra!",('w3letra',0,1),"*Letra a letra*",'show',0x2F8F7A),
 ("Agora, entre uma cena e outra, tem essa marquinha. Toca nela e escolhe: dissolver, empurrar, aproximar. E você decide quanto tempo dura.",('w4passa',0,1),"De *cena em cena*",'point',0x3D55B8),
 ("Quer mexer em tudo de uma vez? Escolhe vários, agrupa, e eles andam juntos. No filme e na timeline!",('w5grupo',0,1),"Tudo *junto*",'thumb',0xD9573A),
 ("Qual vai ser o nome do seu filme? Me conta nos comentários! Curte o vídeo, se inscreve no canal, e até a próxima!",'fim',"",'wave',0x3D55B8)]
V['caixa']=[
 ("A sua mão treme na hora de desenhar um círculo? Então segura, e olha isso!",('f4forma',0,.36),"Mão *tremendo?*",'think',0xD9573A),
 ("Eu sou o AMATCH, e esse é só um dos seis truques de hoje. O da câmera vem primeiro!",'amatch',"*6* truques",'wave',0x5A3FA8),
 ("Vai pro último frame, puxa o canto do quadro, e coloca em cima do personagem. O caminho a câmera faz sozinha.",('f1camara',0,1),"1. *Câmera*",'point',0x3D55B8),
 ("Laço! Ele corta exatamente onde você riscou. Aí é só levar, e aumentar.",('f2laco',0,1),"2. *Laço*",'point',0x2F8F7A),
 ("E com a perspectiva, você puxa os cantos e entorta o desenho.",('f3perspetiva',0,1),"3. *Perspectiva*",'think',0x5A3FA8),
 ("E o truque do começo: desenha, e segura sem levantar. Vira círculo, retângulo, linha reta!",('f4forma',.3,1),"4. Desenha *e segura*",'pen',0xD9573A),
 ("Que cor combina com essa? A bolinha pequena te mostra. É só tocar nela.",('f5harmonia',0,1),"5. *Cor que combina*",'point',0x3D55B8),
 ("Deixa uma imagem de referência do lado, e desenha olhando pra ela.",('f6referencia',0,1),"6. *Referência*",'pen',0x2F8F7A),
 ("E de bônus: adiciona um som, corta o começo, e aperta o play!",('f7som',0,1),"Bônus: *som*",'thumb',0xD9573A),
 ("Qual delas você vai testar primeiro? Comenta aqui, curte o vídeo, se inscreve no canal, e até a próxima!",'fim',"",'wave',0x3D55B8)]
V['exportar']=[
 ("A sua animação ficou pronta. E agora, como você mostra pro mundo?",'amatch',"E *agora?*",'think',0x2F8F7A),
 ("Eu sou o AMATCH. Hoje você aprende a exportar, e a deixar o Animation Studio com a sua cara.",'amatch',"Exporta *e personaliza*",'wave',0x3D55B8),
 ("Abre o menu e toca em Exportar. Pode ser vídeo, GIF, ou uma imagem por quadro.",('x1exporta',0,1),"Vídeo, GIF *ou PNG*",'point',0x3D55B8),
 ("Vai usar em outro programa? Escolhe PNG e liga o Transparente. O papel branco some, e sai só o que você desenhou.",('x2limpo',0,1),"Sem *papel*",'thumb',0x5A3FA8),
 ("Agora, a sua cara. Nas definições, a timeline vai pra cima ou pra baixo, e as ferramentas pra esquerda ou pra direita.",('x3arruma',0,1),"Tudo *no seu lugar*",'point',0x2F8F7A),
 ("E a cor? Escuro, claro, rosa, laranja. Escolhe a que combina com você.",('x4cores',0,1),"A *sua cor*",'show',0xD9573A),
 ("Tá começando? Toca em Aprender. São lições rapidinhas, e você aprende fazendo.",('x5aprende',0,1),"Aprende *fazendo*",'point',0x5A3FA8),
 ("Agora é com você! Se inscreve no canal, curte o vídeo, e comenta aqui o que você vai animar. Até a próxima!",'fim',"",'wave',0x3D55B8)]
V['salto']=[
 ("Como é que um desenho pula em cima de um cubo 3D, e cai no lugar certo?",('s7final',.35,1),"Desenho *no 3D*",'think',0xD9573A),
 ("Eu sou o AMATCH, e vou te mostrar como eu fiz, passo a passo!",'amatch',"Como *eu fiz*",'wave',0x3D55B8),
 ("Primeiro, eu trouxe um quarto 3D pro modo Studio. Com um dedo, ou com a caneta touch, eu ando em volta dele.",('s1cenario',0,1),"1. *O cenário*",'point',0x2F8F7A),
 ("Aí eu marquei o movimento: um keyframe no começo, de lado, e outro no fim, de frente. A volta ficou gravada!",('s2volta',0,1),"2. *A volta*",'point',0x5A3FA8),
 ("Agora o segredo. No modo Desenho, a cadeira e o cubo aparecem atrás da folha. Eu desenho o personagem já em cima da cadeira, sem adivinhar nada.",('s3desenho',0,1),"3. *O desenho*",'pen',0xD9573A),
 ("Depois, quadro a quadro: ele agacha, pega impulso, voa, e cai em cima do cubo. São cinquenta e quatro quadros!",('s4frames',0,1),"4. *Os quadros*",'show',0x3D55B8),
 ("Aperto o play, e confiro o pulo.",('s5reproduz',0,1),"5. *Conferir*",'thumb',0x2F8F7A),
 ("De volta no Studio, tudo junto: o cenário, a volta, e o desenho.",('s6filme',0,1),"6. *Tudo junto*",'point',0x5A3FA8),
 ("E olha a luz! O metal brilha, a madeira reflete, e o sol faz sombra no chão.",('s7final',0,1),"Luz *e sombra*",'show',0xD9573A),
 ("De onde o seu personagem vai pular? Me conta nos comentários! Curte o vídeo, se inscreve no canal, e até a próxima!",'fim',"",'wave',0x3D55B8)]
