# Animation Studio: passagem de trabalho

App Android de animação 2D (quadro a quadro e, no futuro, com ossos) para animadores sem computador. A meta do dono: ser a
primeira ou a segunda melhor app de animação no telemóvel, ao nível de Toon Boom Harmony / Blender no que faz, com a rapidez
do RoughAnimator. Fala com o dono em português.

## Regras do dono (não negociáveis)

- A app é 100% C++ (NativeActivity). Zero Kotlin/Java. Não propor híbridos nem pontes.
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
- O balde pinta-se na GPU (`studio_gpu.hpp`). Pincéis com textura e imagens ainda se calculam na CPU a cada mudança de vista.
- A caneta atual é `caneta-b` (escolhida pelo dono). Traços antigos mantêm o aspeto.

## Estado em 27/12/2026

O dono mediu na versão f382e75 16 fps e 120 ms de GPU com 11 traços, e viu um fio branco pontilhado dentro de um traço
grosso muito ampliado. A versão seguinte reescreve a forma como o traço vai para a GPU (acima). Verificado só no
computador, com OpenGL por programa. **Falta o dono testar no Redmi A5** e mandar o aviso do medidor.

## Por fazer

Pincéis com textura na GPU; biblioteca de pincéis (`AnimBrush.zip`); laço; câmara; exportar vídeo; ossos; duplicar camada;
roda de cores; opções e ordem das camadas; arrastar frames; lista de projetos; menu principal; modo Studio. Nas fases
finais, tirar o aviso da versão, o medidor de zoom e a bolha "até ao frame N".
