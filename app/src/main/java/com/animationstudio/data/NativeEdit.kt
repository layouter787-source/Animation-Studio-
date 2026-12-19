package com.animationstudio.data

/**
 * Editor do projeto com histórico no motor C++ (studio_dedit.hpp). Usa o handle de [NativeDoc.nOpen]. Cada chamada muda o documento
 * em memória, entra no histórico de desfazer/refazer e fica marcada para a próxima gravação ([NativeDoc.nCommit]).
 *
 * Camadas independentes: as operações de frames tocam só na camada pedida; uma camada nova nasce com um frame e segura-o até ao fim.
 * "Frames" e "camadas" são índices (camadas de baixo para cima); os desenhos são ids.
 */
object NativeEdit {
    init {
        val path = System.getProperty("studio.native.path")
        if (path != null) System.load(path) else System.loadLibrary("animation_engine")
    }

    /** Valores de "depois do fim" de uma camada. */
    const val TAIL_HOLD = 0
    const val TAIL_EMPTY = 1
    const val TAIL_LOOP = 2

    /** [passos a desfazer, passos a refazer]. */
    @JvmStatic external fun nHistory(h: Long): LongArray
    @JvmStatic external fun nUndo(h: Long): Boolean
    @JvmStatic external fun nRedo(h: Long): Boolean
    /** O que se fizer entre [nBeginGroup] e [nEndGroup] (aninháveis) é um só passo de desfazer. */
    @JvmStatic external fun nBeginGroup(h: Long)
    @JvmStatic external fun nEndGroup(h: Long)
    @JvmStatic external fun nClearHistory(h: Long)

    /** Acrescenta um traço ao desenho [drawing]; mesmos dados que [NativeDoc.nAddStroke]. */
    @JvmStatic external fun nAddStroke(
        h: Long, drawing: Long, colorArgb: Int, width: Float, taper: Float, hardness: Float, erase: Boolean, mode: Int, brush: String,
        xy: FloatArray, pressure: FloatArray?, time: FloatArray?, fill: IntArray?, png: ByteArray?, img: FloatArray?,
    ): Boolean
    @JvmStatic external fun nRemoveStrokes(h: Long, drawing: Long, indices: IntArray): Boolean
    @JvmStatic external fun nClearDrawing(h: Long, drawing: Long): Boolean

    /** Frame vazio novo na camada, na posição [at]; devolve o id do desenho ou -1. */
    @JvmStatic external fun nInsertFrame(h: Long, layer: Int, at: Int): Long
    /** Cópia independente do frame [at], logo a seguir; devolve o id do desenho ou -1. */
    @JvmStatic external fun nDuplicateFrame(h: Long, layer: Int, at: Int): Long
    /** Mais uma vez o mesmo desenho a seguir ao frame [at] (alarga a exposição). */
    @JvmStatic external fun nExposeFrame(h: Long, layer: Int, at: Int): Boolean
    @JvmStatic external fun nRemoveFrame(h: Long, layer: Int, at: Int): Boolean
    @JvmStatic external fun nMoveFrame(h: Long, layer: Int, from: Int, to: Int): Boolean

    /** Camada nova na posição [index] com um frame vazio; devolve o id da camada ou -1. */
    @JvmStatic external fun nAddLayer(h: Long, index: Int, name: String, kind: Int): Long
    @JvmStatic external fun nRemoveLayer(h: Long, index: Int): Boolean
    @JvmStatic external fun nMoveLayer(h: Long, from: Int, to: Int): Boolean
    /** [name] null, [opacity] < 0, [visible] < 0 (0 oculta, 1 mostra) e [tail] < 0 = não mudam. */
    @JvmStatic external fun nSetLayerProps(h: Long, index: Int, name: String?, opacity: Int, visible: Int, tail: Int): Boolean
    @JvmStatic external fun nSetSceneLength(h: Long, n: Int): Boolean
    /** Navegação (não entra no histórico). */
    @JvmStatic external fun nSetCurrentFrame(h: Long, frame: Int)
}
