package com.animationstudio.domain

/** Ponte JNI do traço (studio_smooth.hpp). */
object NativeStroke {
    init {
        val path = System.getProperty("studio.native.path")
        if (path != null) System.load(path) else System.loadLibrary("animation_engine")
    }

    /** Pontos em blocos (x, y, pressão, tempo); devolve o traço suavizado no mesmo formato. */
    @JvmStatic external fun nSmooth(pts: FloatArray, n: Int, amount: Float): FloatArray
}

/**
 * Suavização do traço por percentagem (0 = sem suavização, 1 = máxima): média móvel ponderada e corte de cantos de Chaikin.
 * A conta vive no C++ (studio_smooth.hpp); aqui só se converte a lista de pontos.
 */
object StrokeSmoothing {
    const val MAX_POINTS = 6000

    fun smooth(points: List<Point>, amount: Float): List<Point> {
        if (amount < 0.01f || points.size < 3) return points
        val a = FloatArray(points.size * 4)
        for (i in points.indices) {
            val p = points[i]
            a[4 * i] = p.x; a[4 * i + 1] = p.y; a[4 * i + 2] = p.p; a[4 * i + 3] = p.t
        }
        val o = NativeStroke.nSmooth(a, points.size, amount)
        return List(o.size / 4) { Point(o[4 * it], o[4 * it + 1], o[4 * it + 2], o[4 * it + 3]) }
    }
}
