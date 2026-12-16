package com.animationstudio.domain

/**
 * Motor do canvas em C++ (studio_canvas.hpp / studio_session.hpp). O Kotlin só guarda os "handles" e pede os píxeis do
 * retângulo alterado. Retângulos: [x0, y0, x1, y1]; vazio quando x1 <= x0.
 *
 * Parâmetros do pincel (20 floats): largura, dureza, fluxo, espaçamento, corda, r, g, b, apagar (0/1), tamanho da ponta,
 * opacidade da ponta, ponta início, ponta fim, ms da ponta, comprimento mín., máx., velocidade-tamanho, velocidade-opacidade,
 * jitter, semente. Vista (4 floats): escala, rotação (rad), tx, ty.
 */
object NativeCanvas {
    init {
        val path = System.getProperty("studio.native.path")
        if (path != null) System.load(path) else System.loadLibrary("animation_engine")
    }

    @JvmStatic external fun nLayerCreate(w: Int, h: Int): Long
    @JvmStatic external fun nLayerDestroy(layer: Long)
    @JvmStatic external fun nSessionCreate(): Long
    @JvmStatic external fun nSessionDestroy(session: Long)
    @JvmStatic external fun nStrokeBegin(session: Long, layer: Long, view: FloatArray, brush: FloatArray, x: Float, y: Float, p: Float, tMs: Float): IntArray
    @JvmStatic external fun nStrokeMove(session: Long, x: Float, y: Float, p: Float, tMs: Float): IntArray
    @JvmStatic external fun nStrokeEnd(session: Long, x: Float, y: Float, p: Float): IntArray
    /** Pinta um traço gravado pelo id do pincel do catálogo C++ (cor ARGB, espessura, ponta, dureza, borracha, modo). Pontos: x,y,pressão,ms. */
    @JvmStatic external fun nRenderBrush(
        layer: Long, brush: String, colorArgb: Int, width: Float, taper: Float, hardness: Float, erase: Boolean, mode: Int,
        taperEnds: Boolean, live: Boolean, pts: FloatArray, n: Int, undo: Boolean,
    ): IntArray
    /** Reduz a camada para rw x rh (média de área) só na parte que cobre o retângulo da folha. Devolve [dx0, dy0, dx1, dy1, píxeis ARGB...]. */
    @JvmStatic external fun nDownscale(layer: Long, rw: Int, rh: Int, x0: Int, y0: Int, x1: Int, y1: Int): IntArray
    /** Descodifica um PNG em C++ (0 se inválido); [nImageSize] dá [largura, altura]; [nImageDestroy] liberta. */
    @JvmStatic external fun nImageLoad(png: ByteArray): Long
    @JvmStatic external fun nImageDestroy(image: Long)
    @JvmStatic external fun nImageSize(image: Long): IntArray
    /** Põe a imagem na camada com a afim [m] (a, b, c, d, tx, ty). [tint] ARGB (0 = sem tingimento), [mode] 0/1/2, [erase] apaga pelo alfa da imagem. */
    @JvmStatic external fun nImageDraw(layer: Long, image: Long, m: FloatArray, alpha: Float, mode: Int, erase: Boolean, tint: Int, undo: Boolean): IntArray
    @JvmStatic external fun nUndo(layer: Long): IntArray
    @JvmStatic external fun nRedo(layer: Long): IntArray
    @JvmStatic external fun nCopyRect(layer: Long, x0: Int, y0: Int, x1: Int, y1: Int, out: IntArray)
    @JvmStatic external fun nTileCount(layer: Long): Int
}
