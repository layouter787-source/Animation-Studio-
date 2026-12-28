# Cada cena: fala, o que se vê, título, pose. ver: 'amatch' (ele em grande), 'filme', ou (gravação, início, fim, recorte)
V={}
V['anuncio']=[
 ("Dá pra criar um desenho animado só com o celular?",'amatch',"Desenho animado *só no celular?*",'think',0x3D55B8),
 ("Dá, sim! Dá só uma olhada nisso.",'pulo',"*Dá sim!*",'show',0xFF7A4D),
 ("Esse bichinho aqui tem só doze desenhos. Doze!",'filme',"Só *12 desenhos*",None,0),
 ("Oi, eu sou o AMATCH, e esse é o Animation Studio.",'amatch',"*Animation Studio*",'wave',0x2F8F7A),
 ("Você desenha com o dedo, como se fosse no papel.",('1desenha',0,1),"Desenha com *o dedo*",'point',0x3D55B8),
 ("Aí cria o próximo quadro, e a sombra do anterior te mostra onde mexer.",('2frames',0,1),"Quadro *a quadro*",'point',0x5A3FA8),
 ("Pra pintar, é só arrastar a cor pra dentro. Pronto, tá pintado!",('3cor',0,1),"Arrasta *a cor*",'thumb',0x2F8F7A),
 ("Tem pincel de grama, de nuvem, de estrela, e até uma lua cheia de crateras.",('4cenario',0,1),"Pincéis *com vida*",'pen',0xD9573A),
 ("Tem varinha mágica, que marca a área com um toque.",('8varinha',0,1),"*Varinha* mágica",'point',0x5A3FA8),
 ("E o conta-gotas com lupa? Segura dois segundos, e a cor é sua.",('7contagotas',0.1,1),"Conta-gotas *com lupa*",'pen',0x3D55B8),
 ("Depois é só apertar o play, e o seu desenho ganha vida.",('5play',0,1),"Aperta *o play*",'show',0x2F8F7A),
 ("No final, você exporta em vídeo ou em GIF, e mostra pra todo mundo!",'filme',"Vídeo *ou GIF*",None,0),
 ("Animation Studio. Desenha, anima e compartilha. Se inscreve no canal, que no próximo vídeo eu te ensino a fazer a sua primeira animação!",'fim',"",'wave',0x3D55B8)]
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
 ("Agora é com você. Faz o seu e me conta nos comentários o que você animou. Até o próximo vídeo!",'fim',"",'wave',0x3D55B8)]
V['ferramentas']=[
 ("Três ferramentas do Animation Studio que vão te economizar muito tempo. A última é a minha favorita.",'amatch',"*3* ferramentas que *poupam tempo*",'show',0x5A3FA8),
 ("Número um: o conta-gotas.",'amatch',"1. *Conta-gotas*",'pen',0x3D55B8),
 ("Sabe quando você quer usar de novo uma cor que já tá no desenho? Segura o dedo em cima dela por dois segundos.",('7contagotas',0,.55),"Segura *2 segundos*",'point',0x3D55B8),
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
 ("Desenha menos, anima mais. Se inscreve no canal, e me conta: o que você vai colocar em loop primeiro?",'fim',"",'wave',0x3D55B8)]
