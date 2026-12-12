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

/** Conteúdo copiável de uma faixa de frames seguidos, na ordem em que estão na timeline. */
fun Project.framesClip(range: IntRange): List<Map<Long, List<BrushStroke>>> {
    val a = range.first.coerceIn(0, frameIds.lastIndex)
    val b = range.last.coerceIn(a, frameIds.lastIndex)
    return (a..b).map { frameClip(it) }
}

/**
 * Cola uma faixa de frames copiada com [framesClip]: o primeiro cai em [position] (0 = antes do primeiro, frameCount = no fim),
 * os seguintes por ordem, empurrando os frames que lá estavam. Fica selecionado o primeiro frame colado.
 */
fun Project.insertFramesAt(position: Int, clips: List<Map<Long, List<BrushStroke>>>): Project {
    if (clips.isEmpty()) return this
    val at = position.coerceIn(0, frameCount)
    var p = this
    clips.forEachIndexed { k, c -> p = p.insertFrameAt(at + k, c) }
    return p.select(at)
}
