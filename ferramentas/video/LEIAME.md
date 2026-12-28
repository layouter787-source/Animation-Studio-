# Vídeos da app, com o AMATCH

O AMATCH é o apresentador fixo: homem, cabelo azul espetado, olhos âmbar, casaco escuro com gola laranja, auscultadores amarelos, o rebento na
camiseta. É um personagem do dono (ele pediu a atitude do Satoru Gojo; o Gojo não se usa, é de outros autores). Narração em português do Brasil.

| Ficheiro | Faz |
|---|---|
| `guioes.py` | As falas, o que se vê em cada uma, o título e o gesto. Um vídeo novo é uma lista nova aqui |
| `rec.cpp` | Conduz a app verdadeira e grava o ecrã, ferramenta a ferramenta |
| `rec_unicas.inc` | As gravações da timeline: loop, vários frames, movimento, câmara ao vivo (`./rec raw letra.ttf u`) |
| `rec_mais.inc` | Pincéis (`p`), efeitos (`e`), Studio (`s`), textos e passagens (`w`), câmara, laço, forma, harmonia, referência e som (`f`; precisa de `raw/referencia.png`), mais pincéis (`b`), exportar e definições (`x`), tempo do conta-gotas (`d`): `./rec raw letra.ttf p` |
| `parte.py` | Corta nas cenas uma narração inteira feita na ElevenLabs: `python parte.py voz.mp3 timeline 1.06` |
| `vozes.py` | Voz de reserva, sem ligação (Kokoro, voz `pm_alex`, licença Apache) |
| `amatch.py` | O desenho do AMATCH: bocas, gestos, olhar |
| `voz-do-canal.md`, `publicar.md` | O que as skills `yt-*` leem antes de escrever; título, capa e descrição de cada vídeo. Antes de um guião novo: `/yt-script` e `/yt-package` |
| `capa.py` | A capa, com o ecrã da app no telemóvel: `python capa.py titulos` |
| `monta.py` | Junta tudo: `python monta.py anuncio` ou `python monta.py anuncio v` (ao alto) |

## A voz do AMATCH

ElevenLabs (conector do dono), modelo `eleven_v4`, voz da biblioteca "Otto de La Luna" (`ycxdm1PRMs962FxyyuJ0`). O guião vai todo numa só geração
(1 crédito por letra; ver o preço antes com `estimate_only`; "busy" = não gerou nem gastou). O áudio baixa-se pelo `fallback_download_url`.
No plano grátis a voz não pode ir em nada comercial (anúncio, canal com ganhos): publicar só com plano pago, ou trocar pela voz de reserva.
O dono pediu a voz do Satoru Gojo: não se clona nem se usa, é a voz de dubladores reais que não autorizaram. Fica a atitude, com voz autorizada.

## Preparar numa pasta à parte (não no repositório)

1. Copiar estes ficheiros para `<pasta>/video` e o ícone da app para `<pasta>/video/icon.img`.
2. `python3 -m venv <pasta>/voz/v` e lá `pip install kokoro-onnx soundfile skia-python`. Para `<pasta>/voz`: `kokoro-v1.0.onnx` e `voices-v1.0.bin`, da
   página de versões de `thewh1teagle/kokoro-onnx` no GitHub (`model-files-v1.0`).
3. De `app/src/main/cpp`: `g++ -std=c++17 -O2 -pthread -I. <pasta>/video/rec.cpp -o <pasta>/video/rec`. Em `<pasta>/video`: `mkdir raw`, `./rec raw Roboto-Medium.ttf`
   (um .ttf: com .otf as palavras da app não aparecem). Letras dos títulos: Inter Display.
4. `vozes.py`, depois `monta.py`. Ver imagens de cada vídeo antes de o enviar: legendas fora da cara, títulos fora do desenho.

Só se mostra e diz o que a app faz. A voz não se consegue ouvir aqui: confirma-se com um programa de transcrição.
