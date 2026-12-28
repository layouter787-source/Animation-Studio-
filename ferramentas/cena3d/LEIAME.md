# Cenário 3D de teste, feito no Blender

`faz.py` faz um cenário com tudo o que os nossos leitores têm de saber: textura, um objeto dentro de outro, rotação, escala desigual, dois ossos, câmara, luz e
animação. Sai em GLB, glTF, OBJ, STL e FBX, com `verdade.json` (onde fica cada vértice no mundo, em cinco frames, dito pelo Blender) e `blender.png`
(como o Blender o pinta no frame 13). Um leitor nosso está certo quando dá as mesmas posições.

`python3.13 -m venv v && v/bin/pip install bpy`, depois `v/bin/python faz.py <pasta absoluta>` (4 segundos). O Blender é só para testar no computador: não entra na app.
O Blender não abre nem grava `.prisma`: para esse continuam a ser precisos ficheiros do dono.
