package com.animationstudio.domain

/**
 * Ponte para o núcleo C++ do projeto (studio_jni.cpp). O Kotlin só guarda números (handles) e pede cada operação ao C++.
 * Cada edição devolve um handle NOVO (o projeto é um valor imutável); o antigo continua válido até [nFree].
 * Os traços vivem no Kotlin; o C++ referencia-os por id (ver [StrokeRegistry]).
 * Nos testes JVM a biblioteca vem de -Dstudio.native.path (compilada pela tarefa buildHostStudio); na app, de
 * libanimation_engine.so.
 */
object NativeStudio {
    init {
        val path = System.getProperty("studio.native.path")
        if (path != null) System.load(path) else System.loadLibrary("animation_engine")
    }

    @JvmStatic external fun nInitial(): Long
    @JvmStatic external fun nFree(h: Long)
    @JvmStatic external fun nLiveCount(): Int

    @JvmStatic external fun nFrameCount(h: Long): Int
    @JvmStatic external fun nCurrentFrame(h: Long): Int
    @JvmStatic external fun nNextId(h: Long): Long
    @JvmStatic external fun nLayerCount(h: Long): Int
    @JvmStatic external fun nFrameIds(h: Long): LongArray

    /** [id, tipo (0 desenho, 1 cenário), opacidade %, visível (0/1)]. */
    @JvmStatic external fun nLayerInfo(h: Long, i: Int): LongArray
    @JvmStatic external fun nLayerName(h: Long, i: Int): String

    /** Todos os desenhos da camada: [id do desenho, serial, n, n ids de traços]*. */
    @JvmStatic external fun nLayerDrawings(h: Long, i: Int): LongArray

    /** Exposição da camada: pares [id do frame, id do desenho]. */
    @JvmStatic external fun nLayerCels(h: Long, i: Int): LongArray
    @JvmStatic external fun nStrokeIds(h: Long, layerId: Long, frame: Int): LongArray

    /** Fichas libertadas: pares [tipo (0 traço, 1 versão de desenho), id]. */
    @JvmStatic external fun nDrainReleased(): LongArray

    @JvmStatic external fun nSelect(h: Long, i: Int): Long
    @JvmStatic external fun nAddStroke(h: Long, layerId: Long, strokeId: Long): Long
    @JvmStatic external fun nSetCurrentStrokes(h: Long, layerId: Long, strokeIds: LongArray): Long
    @JvmStatic external fun nInsertFrameAt(h: Long, position: Int, layerIds: LongArray, counts: IntArray, strokeIds: LongArray): Long

    @JvmStatic external fun nAddFrame(h: Long): Long
    @JvmStatic external fun nDuplicateFrame(h: Long): Long
    @JvmStatic external fun nDeleteFrame(h: Long): Long
    @JvmStatic external fun nSeparateScenery(h: Long, layerId: Long): Long
    @JvmStatic external fun nAddLayer(h: Long, kind: Int): Long
    @JvmStatic external fun nDuplicateLayer(h: Long, id: Long): Long
    @JvmStatic external fun nRenameLayer(h: Long, id: Long, name: String): Long
    @JvmStatic external fun nSetLayerOpacity(h: Long, id: Long, pct: Int): Long
    @JvmStatic external fun nToggleLayerVisible(h: Long, id: Long): Long
    @JvmStatic external fun nDeleteLayer(h: Long, id: Long): Long
    @JvmStatic external fun nMoveLayer(h: Long, id: Long, delta: Int): Long

    @JvmStatic external fun nExtendHold(h: Long, index: Int, count: Int): Long
    @JvmStatic external fun nShrinkHold(h: Long, index: Int, count: Int): Long
    @JvmStatic external fun nHoldStart(h: Long, index: Int): Int
    @JvmStatic external fun nHoldEnd(h: Long, index: Int): Int
    @JvmStatic external fun nSameExposure(h: Long, a: Int, b: Int): Boolean

    /** Monta um projeto a partir de peças (ver studio_jni.cpp). */
    @JvmStatic external fun nBuild(
        frameIds: LongArray, current: Int, nextId: Long, layerIds: LongArray, layerMeta: LongArray, names: Array<String>,
        drawings: LongArray, cels: LongArray,
    ): Long

    /** [índice, direção, terminou (0/1)]. Modo: 0 uma vez, 1 loop, 2 ping-pong. */
    @JvmStatic external fun nNextPlaybackStep(index: Int, count: Int, mode: Int, direction: Int): IntArray

    /** Balde: máscara w*h (1 = preencher) a partir do toque, ou null se não há onde preencher (ver studio_fill.hpp). */
    @JvmStatic external fun nComputeFill(
        argb: IntArray, w: Int, h: Int, sx: Int, sy: Int, inkAlpha: Int, colorTol: Int, gapCells: Int, growCap: Int,
    ): ByteArray?

    /** Polígonos do traço de tinta: [n, x0, y0, ...]* (ver studio_ink.hpp). */
    @JvmStatic external fun nInkOutline(xy: FloatArray, pressure: FloatArray, timeMs: FloatArray, params: FloatArray): FloatArray

    /** Corda de suavização: estado [x, y, direção x, direção y], atualizado no lugar. */
    @JvmStatic external fun nRopeStart(state: FloatArray, x: Float, y: Float)
    @JvmStatic external fun nRopeNext(state: FloatArray, x: Float, y: Float, ropePx: Float)
    @JvmStatic external fun nRopeFinish(state: FloatArray, x: Float, y: Float, ropePx: Float): FloatArray

    /** Toques de pincel numa só imagem (ver studio_dabs.hpp): primeiro o plano [x0, y0, w, h, resolução], depois as imagens. */
    @JvmStatic external fun nDabPlan(dabs: FloatArray, n: Int, live: Boolean, plan: FloatArray): Boolean
    @JvmStatic external fun nDabRender(
        dabs: FloatArray, n: Int, plan: FloatArray, kind: Int, hardness: Float, flow: Float, bristle: Float, variant: Int, grain: Float,
        tex: FloatArray?, out: IntArray,
    )

    // ---- geração dos toques e das linhas dos pincéis (studio_brush.hpp) ----
    /** Toques redondos: x, y, tamanho, rotação, opacidade por toque. */
    @JvmStatic external fun nGenDabs(xy: FloatArray, n: Int, width: Float, taper: Float, spacing: Float): FloatArray
    @JvmStatic external fun nGenPenDabs(xy: FloatArray, n: Int, width: Float, spacing: Float, fade: Float, minAlpha: Float, jitter: Float, seed: Int): FloatArray
    @JvmStatic external fun nGenStamps(xy: FloatArray, n: Int, width: Float, kind: Int, density: Int, scatter: Float, spacing: Float, sizeJitter: Float, seed: Int): FloatArray

    /** [espessura da linha, pontos por linha, nº de linhas, depois as linhas: x0, y0, x1, y1, ...]. */
    @JvmStatic external fun nGenParallel(xy: FloatArray, n: Int, width: Float, lines: Int): FloatArray
}
