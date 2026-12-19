package com.animationstudio.data

/**
 * Projeto em disco no motor C++ (studio_pstore.hpp): diário binário com checksums, gravação só do que mudou.
 * O Kotlin só guarda o handle (Long). Nos testes JVM a biblioteca vem de -Dstudio.native.path; na app, de libanimation_engine.so.
 *
 * Entrega: nSetMeta / nSetScene / nSetLayer / nBeginDrawing + nAddStroke* + nEndDrawing / nKeepDrawings, e nCommit grava.
 * Leitura: nMeta, nScene, nLayer*, nDrawingStrokes, nStroke.
 */
object NativeDoc {
    init {
        val path = System.getProperty("studio.native.path")
        if (path != null) System.load(path) else System.loadLibrary("animation_engine")
    }

    @JvmStatic external fun nLastError(): String
    /** Abre (ou cria) o projeto. 0 = falhou (ver [nLastError]); um ficheiro que não abre não é tocado. */
    @JvmStatic external fun nOpen(path: String, create: Boolean): Long
    @JvmStatic external fun nClose(h: Long)

    @JvmStatic external fun nImportBegin(): Long
    @JvmStatic external fun nImportAppend(buf: Long, data: ByteArray, n: Int)
    /** Converte o conteúdo lido (JSON v1 ou ficheiro de projeto) em [dest]. Pares chave/valor em [fallback] preenchem o que faltar. */
    @JvmStatic external fun nImportFinish(buf: Long, dest: String, fallback: Array<String>): Long
    /** [recuperado (0/1), imagens descartadas, traços importados]. */
    @JvmStatic external fun nImportReport(h: Long): LongArray
    /** Identidade (chave, valor, ...) do ficheiro pequeno ao lado do projeto; null se não existe. */
    @JvmStatic external fun nPeekInfo(path: String): Array<String>?

    @JvmStatic external fun nMeta(h: Long): Array<String>
    /** [quadro atual, duração fixa, próximo id, duração efetiva, nº de camadas, registos ilegíveis, desenhos em falta, tamanho do ficheiro]. */
    @JvmStatic external fun nScene(h: Long): LongArray
    /** [id, tipo, opacidade, visível, fim]. */
    @JvmStatic external fun nLayer(h: Long, i: Int): LongArray
    @JvmStatic external fun nLayerName(h: Long, i: Int): String
    @JvmStatic external fun nLayerFrames(h: Long, i: Int): LongArray
    @JvmStatic external fun nLayerDrawings(h: Long, i: Int): LongArray
    /** Desenho mostrado em cada instante 0..n-1 (-1 = nada). */
    @JvmStatic external fun nLayerCels(h: Long, i: Int, n: Int): LongArray
    @JvmStatic external fun nDrawingStrokes(h: Long, drawingId: Long): Int
    /**
     * [0] FloatArray(largura, ponta, dureza), [1] IntArray(cor, apagar, modo), [2] String pincel, [3] FloatArray xy,
     * [4] FloatArray pressão ou null, [5] FloatArray tempo ou null, [6] IntArray preenchimento (x, y, w, h, bits da unidade, corridas...) ou null,
     * [7] ByteArray png ou null, [8] FloatArray imagem (w, h, a, b, c, d, tx, ty) ou null.
     */
    @JvmStatic external fun nStroke(h: Long, drawingId: Long, i: Int): Array<Any?>?

    @JvmStatic external fun nSetMeta(h: Long, key: String, value: String)
    @JvmStatic external fun nSetScene(h: Long, currentFrame: Int, sceneLength: Int, nextId: Long)
    @JvmStatic external fun nSetLayer(
        h: Long, index: Int, id: Long, name: String, kind: Int, opacity: Int, visible: Boolean, tail: Int,
        frames: LongArray, drawingIds: LongArray,
    )
    @JvmStatic external fun nTrimLayers(h: Long, count: Int)
    @JvmStatic external fun nBeginDrawing(h: Long, id: Long)
    @JvmStatic external fun nAddStroke(
        h: Long, colorArgb: Int, width: Float, taper: Float, hardness: Float, erase: Boolean, mode: Int, brush: String,
        xy: FloatArray, pressure: FloatArray?, time: FloatArray?, fill: IntArray?, png: ByteArray?, img: FloatArray?,
    ): Boolean
    @JvmStatic external fun nEndDrawing(h: Long)
    /** Mantém só estes desenhos. */
    @JvmStatic external fun nKeepDrawings(h: Long, ids: LongArray)
    /** Grava o que mudou: [ok, registos escritos, bytes, tamanho do ficheiro, compactou (0/1)]. */
    @JvmStatic external fun nCommit(h: Long): LongArray
    /**
     * Compõe o frame [frame] (camadas independentes, "depois do fim" de cada camada, cache de desenhos) e escreve-o em [out] como ARGB
     * opaco (para Bitmap.setPixels); [out] precisa de w*h inteiros. A folha é desenhada ao tamanho w x h (o do projeto).
     */
    /**
     * Miniatura do frame [frame] de uma folha de [w] x [height], a caber em [maxW] x [maxH] (nunca amplia): [largura, altura, ARGB...],
     * ou null se o projeto não está aberto. Usa a mesma cache de desenhos que [nRenderFrame].
     */
    @JvmStatic external fun nThumbFrame(h: Long, frame: Int, w: Int, height: Int, maxW: Int, maxH: Int): IntArray?
    @JvmStatic external fun nRenderFrame(h: Long, frame: Int, w: Int, height: Int, out: IntArray): Boolean
}
