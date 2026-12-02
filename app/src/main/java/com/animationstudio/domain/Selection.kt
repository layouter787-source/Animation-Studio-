package com.animationstudio.domain

/**
 * Ponte JNI da seleção por máscara (studio_select.hpp via studio_select_jni.hpp). Toda a lógica (formas, laço, varinha mágica,
 * somar/subtrair, inverter, expandir/contrair, suavizar, caixa e contorno) está no C++; o Kotlin só guarda a máscara.
 * Máscara = ByteArray de w·h (0 fora, 1 dentro), por linhas; cada célula = 1/k de unidade da folha.
 */
object NativeSelect {
    init {
        val path = System.getProperty("studio.native.path")
        if (path != null) System.load(path) else System.loadLibrary("animation_engine")
    }

    @JvmStatic external fun nShape(w: Int, h: Int, k: Int, x0: Float, y0: Float, x1: Float, y1: Float, ellipse: Int): ByteArray
    @JvmStatic external fun nPolygon(w: Int, h: Int, k: Int, xy: FloatArray, n: Int): ByteArray
    @JvmStatic external fun nWand(argb: IntArray, w: Int, h: Int, sx: Int, sy: Int, tol: Int, contiguous: Int): ByteArray
    @JvmStatic external fun nCombine(a: ByteArray, b: ByteArray, count: Int, op: Int): ByteArray
    @JvmStatic external fun nInvert(a: ByteArray, count: Int): ByteArray
    @JvmStatic external fun nResize(a: ByteArray, w: Int, h: Int, r: Int): ByteArray
    @JvmStatic external fun nSmooth(a: ByteArray, w: Int, h: Int, r: Int): ByteArray

    /** (x0, y0, x1, y1, número de células) com a caixa em células, [x0, x1) × [y0, y1). */
    @JvmStatic external fun nBounds(a: ByteArray, w: Int, h: Int): IntArray
    @JvmStatic external fun nCrop(a: ByteArray, w: Int, h: Int, x0: Int, y0: Int, x1: Int, y1: Int): ByteArray

    /** Contorno em segmentos (x0, y0, x1, y1, ...) em unidades da folha. */
    @JvmStatic external fun nOutline(a: ByteArray, w: Int, h: Int, k: Int): FloatArray
}

/** Como uma nova seleção se junta à que já existe. */
object SelOp {
    const val REPLACE = 0
    const val ADD = 1
    const val SUBTRACT = 2
    const val INTERSECT = 3
}
