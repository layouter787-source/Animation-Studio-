package com.animationstudio.domain

/** Ponte JNI da geometria do editor (studio_edit.hpp): ponto em polígono, elipse, super-amostragem, passo da reprodução, perspetiva. */
object NativeEdit {
    init {
        val path = System.getProperty("studio.native.path")
        if (path != null) System.load(path) else System.loadLibrary("animation_engine")
    }

    @JvmStatic external fun nPointInPolygon(px: Float, py: Float, xy: FloatArray, n: Int): Boolean
    @JvmStatic external fun nEllipse(ax: Float, ay: Float, bx: Float, by: Float, steps: Int): FloatArray
    @JvmStatic external fun nSupersample(w: Int, h: Int, zoom: Float): Int
    @JvmStatic external fun nPlaybackStep(index: Int, count: Int, mode: Int, dir: Int): IntArray
    @JvmStatic external fun nQuadPoint(q: FloatArray, op: Int, i: Int): FloatArray
    @JvmStatic external fun nQuadDragEdge(q: FloatArray, i: Int, dx: Float, dy: Float): FloatArray
    @JvmStatic external fun nQuadRotate(q: FloatArray, px: Float, py: Float, rad: Float): FloatArray
    @JvmStatic external fun nCountInside(poly: FloatArray, n: Int, pts: FloatArray, m: Int): Int
    @JvmStatic external fun nQuadArea(q: FloatArray): Float
}

internal fun List<Point>.toXy(): FloatArray {
    val a = FloatArray(size * 2)
    for (i in indices) { a[2 * i] = this[i].x; a[2 * i + 1] = this[i].y }
    return a
}

internal fun FloatArray.toPoints(): List<Point> = List(size / 2) { Point(this[2 * it], this[2 * it + 1]) }
