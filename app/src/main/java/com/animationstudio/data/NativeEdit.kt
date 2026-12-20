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

    /** Modo de traço que marca uma linha de fecho de falhas: invisível, mas o balde trata-a como tinta (usar em [nAddStroke]). */
    const val MODE_GAP_CLOSER = 3

    /**
     * Balde: preenche com [argb] a região em (sx, sy) do desenho, sobre a folha de [w] x [height]. Valores < 0 em [inkAlpha],
     * [tolerance] e [gapCells] = os do motor. Entra no histórico. false se não há região (parede, fora da folha).
     */
    @JvmStatic external fun nBucket(h: Long, drawing: Long, w: Int, height: Int, sx: Int, sy: Int, argb: Int, inkAlpha: Int, tolerance: Int, gapCells: Int): Boolean
    /** Arrastar para preencher: [xy] são os pontos do dedo; cada região atravessada é preenchida uma vez, num só passo de desfazer. Devolve quantas. */
    @JvmStatic external fun nBucketDrag(h: Long, drawing: Long, w: Int, height: Int, xy: FloatArray, argb: Int, inkAlpha: Int, tolerance: Int, gapCells: Int): Int

    /** Índices dos traços de tinta que o laço [poly] (pares x,y) apanha (pelo menos metade dos pontos dentro). Apagar: [nRemoveStrokes]. */
    @JvmStatic external fun nLassoSelect(h: Long, drawing: Long, poly: FloatArray): IntArray
    /** [x0, y0, x1, y1] que envolve os traços [indices], ou null. */
    @JvmStatic external fun nStrokeBounds(h: Long, drawing: Long, indices: IntArray): FloatArray?
    /** Move/roda/escala os traços: x' = a·x + c·y + tx ; y' = b·x + d·y + ty. Uma só ação de desfazer. */
    @JvmStatic external fun nTransformStrokes(h: Long, drawing: Long, indices: IntArray, a: Float, b: Float, c: Float, d: Float, tx: Float, ty: Float): Boolean
    /** Valores de `kinds` da borracha de traço inteiro. */
    const val ERASE_INK = 1
    const val ERASE_FILL = 2
    const val ERASE_BOTH = 3

    /**
     * Borracha de traço inteiro: apaga o que o caminho do dedo [xy] (pares x,y) toca, com a borracha de raio [radius]; [kinds] escolhe
     * tinta, preenchimentos ou ambos. Traços de apagar e linhas de fecho de falhas ficam de fora. Um só passo de desfazer; devolve quantos saíram.
     */
    @JvmStatic external fun nEraseWhole(h: Long, drawing: Long, xy: FloatArray, radius: Float, kinds: Int): Int
    /** Preenche o interior do laço com [argb], sobre a folha de [w] x [height]. */
    @JvmStatic external fun nLassoFill(h: Long, drawing: Long, w: Int, height: Int, poly: FloatArray, argb: Int): Boolean
}
