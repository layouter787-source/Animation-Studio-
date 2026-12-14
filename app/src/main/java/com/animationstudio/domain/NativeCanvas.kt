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
    /** Pinta um traço já gravado (ver studio_canvas_jni.hpp: spec de 25 floats, pontos x,y,pressão,ms). Devolve o retângulo alterado. */
    @JvmStatic external fun nRenderStroke(layer: Long, spec: FloatArray, pts: FloatArray, n: Int, undo: Boolean): IntArray
    @JvmStatic external fun nUndo(layer: Long): IntArray
    @JvmStatic external fun nRedo(layer: Long): IntArray
    @JvmStatic external fun nCopyRect(layer: Long, x0: Int, y0: Int, x1: Int, y1: Int, out: IntArray)
    @JvmStatic external fun nTileCount(layer: Long): Int
}
