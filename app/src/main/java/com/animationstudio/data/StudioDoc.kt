package com.animationstudio.data

import java.io.File

/**
 * O projeto aberto no editor: o documento vive no motor C++ ([NativeDoc], [NativeEdit]); isto é a única porta da interface para ele.
 * Cada alteração (editar, desfazer, refazer) sobe a [revision]; [scene] devolve uma vista só de leitura, refeita só quando a revisão muda.
 * Camadas independentes: cada camada tem os seus frames e o seu "depois do fim"; a duração da cena segue a camada mais longa.
 * Seguro entre fios: as chamadas ao motor são serializadas (o desenho pode compor um frame enquanto a interface edita).
 */
class StudioDoc private constructor(private val h: Long, val file: File) {
    /** Camada vista pela interface. [frames] são os desenhos por posição; [cels] o que a camada mostra em cada instante da cena (-1 = nada). */
    class Layer(
        val id: Long, val index: Int, val name: String, val kind: Int, val opacity: Int, val visible: Boolean, val tail: Int,
        val frames: LongArray, val cels: LongArray,
    )

    class Scene(val revision: Long, val currentFrame: Int, val length: Int, val layers: List<Layer>)

    /** Dados de um traço novo (mesmos campos que o motor guarda). */
    class StrokeIn(
        val colorArgb: Int, val width: Float, val taper: Float, val hardness: Float, val erase: Boolean, val mode: Int, val brush: String,
        val xy: FloatArray, val pressure: FloatArray? = null, val time: FloatArray? = null,
    )

    private val lock = Any()
    private var closed = false
    var revision = 0L
        private set
    private var cached: Scene? = null

    val isOpen: Boolean get() = synchronized(lock) { !closed }

    private fun changed(ok: Boolean): Boolean {
        if (ok) { revision++; cached = null }
        return ok
    }

    /** Vista atual do documento. */
    fun scene(): Scene = synchronized(lock) {
        cached?.let { return it }
        if (closed) return Scene(revision, 0, 1, emptyList())
        val sc = NativeDoc.nScene(h)
        val len = sc[3].toInt().coerceAtLeast(1)
        val layers = List(sc[4].toInt()) { i ->
            val info = NativeDoc.nLayer(h, i)
            Layer(
                id = info[0], index = i, name = NativeDoc.nLayerName(h, i), kind = info[1].toInt(), opacity = info[2].toInt(),
                visible = info[3] != 0L, tail = info[4].toInt(), frames = NativeDoc.nLayerFrames(h, i), cels = NativeDoc.nLayerCels(h, i, len),
            )
        }
        Scene(revision, sc[0].toInt().coerceIn(0, len - 1), len, layers).also { cached = it }
    }

    // ---- histórico ----
    fun canUndo(): Boolean = synchronized(lock) { !closed && NativeEdit.nHistory(h)[0] > 0 }
    fun canRedo(): Boolean = synchronized(lock) { !closed && NativeEdit.nHistory(h)[1] > 0 }
    fun undo(): Boolean = synchronized(lock) { !closed && changed(NativeEdit.nUndo(h)) }
    fun redo(): Boolean = synchronized(lock) { !closed && changed(NativeEdit.nRedo(h)) }

    /** Tudo o que [block] fizer é um só passo de desfazer. */
    fun <T> group(block: () -> T): T {
        synchronized(lock) { if (!closed) NativeEdit.nBeginGroup(h) }
        try {
            return block()
        } finally {
            synchronized(lock) { if (!closed) { NativeEdit.nEndGroup(h); revision++; cached = null } }
        }
    }

    // ---- desenho ----
    /** Desenho que a camada [layer] mostra no instante [t] (-1 = nada). */
    fun drawingAt(layer: Int, t: Int): Long {
        val l = scene().layers.getOrNull(layer) ?: return -1L
        return l.cels.getOrElse(t) { -1L }
    }

    fun addStroke(drawing: Long, s: StrokeIn): Boolean = synchronized(lock) {
        !closed && changed(
            NativeEdit.nAddStroke(h, drawing, s.colorArgb, s.width, s.taper, s.hardness, s.erase, s.mode, s.brush, s.xy, s.pressure, s.time, null, null, null),
        )
    }

    fun strokeCount(drawing: Long): Int = synchronized(lock) { if (closed) 0 else NativeDoc.nDrawingStrokes(h, drawing).coerceAtLeast(0) }
    fun removeStrokes(drawing: Long, indices: IntArray): Boolean = synchronized(lock) { !closed && changed(NativeEdit.nRemoveStrokes(h, drawing, indices)) }
    fun clearDrawing(drawing: Long): Boolean = synchronized(lock) { !closed && changed(NativeEdit.nClearDrawing(h, drawing)) }

    // ---- frames (por camada) ----
    fun insertFrame(layer: Int, at: Int): Long = synchronized(lock) { if (closed) -1L else NativeEdit.nInsertFrame(h, layer, at).also { changed(it > 0) } }
    fun duplicateFrame(layer: Int, at: Int): Long = synchronized(lock) { if (closed) -1L else NativeEdit.nDuplicateFrame(h, layer, at).also { changed(it > 0) } }
    fun exposeFrame(layer: Int, at: Int): Boolean = synchronized(lock) { !closed && changed(NativeEdit.nExposeFrame(h, layer, at)) }
    fun removeFrame(layer: Int, at: Int): Boolean = synchronized(lock) { !closed && changed(NativeEdit.nRemoveFrame(h, layer, at)) }
    fun moveFrame(layer: Int, from: Int, to: Int): Boolean = synchronized(lock) { !closed && changed(NativeEdit.nMoveFrame(h, layer, from, to)) }

    // ---- camadas ----
    fun addLayer(index: Int, name: String, kind: Int = 0): Long = synchronized(lock) { if (closed) -1L else NativeEdit.nAddLayer(h, index, name, kind).also { changed(it > 0) } }
    fun removeLayer(index: Int): Boolean = synchronized(lock) { !closed && changed(NativeEdit.nRemoveLayer(h, index)) }
    fun moveLayer(from: Int, to: Int): Boolean = synchronized(lock) { !closed && changed(NativeEdit.nMoveLayer(h, from, to)) }
    fun setLayer(index: Int, name: String? = null, opacity: Int = -1, visible: Int = -1, tail: Int = -1): Boolean =
        synchronized(lock) { !closed && changed(NativeEdit.nSetLayerProps(h, index, name, opacity, visible, tail)) }

    fun setSceneLength(n: Int): Boolean = synchronized(lock) { !closed && changed(NativeEdit.nSetSceneLength(h, n)) }

    /** Navegação: não entra no histórico nem mexe no documento além do frame atual. */
    fun setCurrentFrame(frame: Int) = synchronized(lock) {
        if (!closed) { NativeEdit.nSetCurrentFrame(h, frame); cached = null }
    }

    // ---- ferramentas sobre o desenho (balde, laço) ----
    fun bucket(drawing: Long, w: Int, height: Int, sx: Int, sy: Int, argb: Int, gapCells: Int = -1): Boolean =
        synchronized(lock) { !closed && changed(NativeEdit.nBucket(h, drawing, w, height, sx, sy, argb, -1, -1, gapCells)) }

    fun bucketDrag(drawing: Long, w: Int, height: Int, xy: FloatArray, argb: Int, gapCells: Int = -1): Int =
        synchronized(lock) { if (closed) 0 else NativeEdit.nBucketDrag(h, drawing, w, height, xy, argb, -1, -1, gapCells).also { changed(it > 0) } }

    fun lassoSelect(drawing: Long, poly: FloatArray): IntArray = synchronized(lock) { if (closed) IntArray(0) else NativeEdit.nLassoSelect(h, drawing, poly) }
    fun strokeBounds(drawing: Long, indices: IntArray): FloatArray? = synchronized(lock) { if (closed) null else NativeEdit.nStrokeBounds(h, drawing, indices) }
    fun transformStrokes(drawing: Long, idx: IntArray, a: Float, b: Float, c: Float, d: Float, tx: Float, ty: Float): Boolean =
        synchronized(lock) { !closed && changed(NativeEdit.nTransformStrokes(h, drawing, idx, a, b, c, d, tx, ty)) }
    fun lassoFill(drawing: Long, w: Int, height: Int, poly: FloatArray, argb: Int): Boolean =
        synchronized(lock) { !closed && changed(NativeEdit.nLassoFill(h, drawing, w, height, poly, argb)) }

    /** Borracha de traço inteiro: devolve quantos traços saíram (ver [NativeEdit.nEraseWhole]). */
    fun eraseWhole(drawing: Long, xy: FloatArray, radius: Float, kinds: Int = NativeEdit.ERASE_BOTH): Int =
        synchronized(lock) { if (closed) 0 else NativeEdit.nEraseWhole(h, drawing, xy, radius, kinds).also { changed(it > 0) } }

    // ---- imagem ----
    /** Compõe o frame [frame] em [out] (w*height ARGB opaco). */
    fun render(frame: Int, w: Int, height: Int, out: IntArray): Boolean =
        synchronized(lock) { !closed && NativeDoc.nRenderFrame(h, frame, w, height, out) }

    /** Miniatura a caber em [maxW] x [maxH]: [largura, altura, ARGB...] ou null. */
    fun thumb(frame: Int, w: Int, height: Int, maxW: Int, maxH: Int): IntArray? =
        synchronized(lock) { if (closed) null else NativeDoc.nThumbFrame(h, frame, w, height, maxW, maxH) }

    // ---- gravação ----
    /** Grava só o que mudou. */
    fun save(): Boolean = synchronized(lock) { !closed && NativeDoc.nCommit(h).let { it.isNotEmpty() && it[0] == 1L } }

    fun meta(): Map<String, String> = synchronized(lock) {
        val kv = if (closed) emptyArray() else NativeDoc.nMeta(h)
        val m = HashMap<String, String>()
        var i = 0
        while (i + 1 < kv.size) { m[kv[i]] = kv[i + 1]; i += 2 }
        m
    }

    fun setMeta(key: String, value: String) = synchronized(lock) { if (!closed) NativeDoc.nSetMeta(h, key, value) }

    fun close() = synchronized(lock) {
        if (!closed) { closed = true; cached = null; NativeDoc.nClose(h) }
    }

    companion object {
        /** Abre (ou cria) o projeto; null se não abre. */
        fun open(file: File, create: Boolean): StudioDoc? {
            val h = NativeDoc.nOpen(file.path, create)
            return if (h == 0L) null else StudioDoc(h, file)
        }
    }
}
