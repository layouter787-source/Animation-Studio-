package com.animationstudio.domain

/**
 * Insere um frame na posição [position] (0 = antes do primeiro, frameCount = depois do último) e seleciona-o.
 * Camadas de desenho recebem [content] (se existir, em cópia independente); cenários continuam o desenho do
 * frame vizinho anterior (ou do primeiro, se inserido no início).
 */
fun Project.insertFrameAt(position: Int, content: Map<Long, List<BrushStroke>> = emptyMap()): Project {
    val layerIds = ArrayList<Long>()
    val counts = ArrayList<Int>()
    val strokeIds = ArrayList<Long>()
    for ((layerId, strokes) in content) {
        layerIds.add(layerId)
        counts.add(strokes.size)
        for (s in strokes) strokeIds.add(StrokeRegistry.idOf(s))
    }
    return fenced {
        Project.of(NativeStudio.nInsertFrameAt(handle, position, layerIds.toLongArray(), counts.toIntArray(), strokeIds.toLongArray()))
    }
}

/** Conteúdo copiável de um frame: traços das camadas de desenho. O cenário é partilhado e não entra na cópia. */
fun Project.frameClip(index: Int): Map<Long, List<BrushStroke>> {
    val fid = frameIds[index.coerceIn(0, frameIds.lastIndex)]
    val out = LinkedHashMap<Long, List<BrushStroke>>()
    for (l in layers) {
        if (l.kind != LayerKind.DRAWING) continue
        val d = l.drawingAt(fid) ?: continue
        out[l.id] = d.strokes
    }
    return out
}

/** Desenho de uma faixa de frames seguidos de UMA camada (seleção horizontal), na ordem da timeline. */
fun Project.layerClip(layerId: Long, range: IntRange): List<List<BrushStroke>> {
    val a = range.first.coerceIn(0, frameIds.lastIndex)
    val b = range.last.coerceIn(a, frameIds.lastIndex)
    return (a..b).map { strokesAt(layerId, it) }
}

/**
 * Cola na camada [layerId] a faixa copiada com [layerClip]: o primeiro desenho cai no frame [at] e os seguintes nos frames
 * seguintes, substituindo o que lá estava nessa camada. As outras camadas não mudam. Se a faixa passar do fim, a timeline
 * ganha frames em branco até caber (5 frames copiados a seguir ao 5.º dão 10). Fica selecionado o frame [at].
 */
fun Project.pasteLayerClip(layerId: Long, at: Int, clips: List<List<BrushStroke>>): Project {
    if (clips.isEmpty() || layers.none { it.id == layerId }) return this
    val start = at.coerceAtLeast(0)
    var p = this
    while (p.frameCount < start + clips.size) p = p.insertFrameAt(p.frameCount)
    clips.forEachIndexed { k, strokes ->
        p = p.select(start + k)
        val old = p.strokesAt(layerId, start + k).size
        if (old > 0) p = p.removeElements(layerId, (0 until old).toSet())
        for (s in strokes) p = p.addStroke(layerId, s)
    }
    return p.select(start)
}
