# Vídeos da app, com o Kai

O Kai é o apresentador fixo: homem, cabelo azul espetado, olhos âmbar, casaco escuro com gola laranja, auscultadores amarelos, o rebento na
camiseta. É um personagem do dono (ele pediu a atitude do Satoru Gojo; o Gojo não se usa, é de outros autores). Narração em português do Brasil.

| Ficheiro | Faz |
|---|---|
| `guioes.py` | As falas, o que se vê em cada uma, o título e o gesto. Um vídeo novo é uma lista nova aqui |
| `rec.cpp` | Conduz a app verdadeira e grava o ecrã, ferramenta a ferramenta |
| `vozes.py` | Diz as falas (Kokoro, voz `pm_alex`, licença Apache) |
| `kai.py` | O desenho do Kai: bocas, gestos, olhar |
| `monta.py` | Junta tudo: `python monta.py anuncio` ou `python monta.py anuncio v` (ao alto) |

## Preparar numa pasta à parte (não no repositório)

1. Copiar estes ficheiros para `<pasta>/video` e o ícone da app para `<pasta>/video/icon.img`.
2. `python3 -m venv <pasta>/voz/v` e lá `pip install kokoro-onnx soundfile skia-python`. Para `<pasta>/voz`: `kokoro-v1.0.onnx` e `voices-v1.0.bin`, da
   página de versões de `thewh1teagle/kokoro-onnx` no GitHub (`model-files-v1.0`).
3. De `app/src/main/cpp`: `g++ -std=c++17 -O2 -pthread -I. <pasta>/video/rec.cpp -o <pasta>/video/rec`. Em `<pasta>/video`: `mkdir raw`, `./rec raw Roboto-Medium.ttf`
   (um .ttf: com .otf as palavras da app não aparecem). Letras dos títulos: Inter Display.
4. `vozes.py`, depois `monta.py`. Ver imagens de cada vídeo antes de o enviar: legendas fora da cara, títulos fora do desenho.

Só se mostra e diz o que a app faz. A voz não se consegue ouvir aqui: confirma-se com um programa de transcrição.
