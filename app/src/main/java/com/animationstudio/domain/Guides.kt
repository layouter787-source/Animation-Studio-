package com.animationstudio.domain

/** Tipo de régua (valores iguais aos de studio_guides.hpp). */
enum class GuideKind(val code: Int) { LINE(1), ELLIPSE(2), RECT(3), MIRROR(4) }

/** Ferramenta de apoio: forma gerada pelo arrasto (valores iguais a studio::guides::Shape). */
enum class AssistShape(val code: Int) { LINE(1), RECT(2), SQUARE(3), ELLIPSE(4), CIRCLE(5) }

/**
 * Régua no ecrã: centro, meias-dimensões e rotação (rad). Reta/espelho: eixo pelo centro com direção [rot].
 * [count] do espelho: 2 = reflexão, >2 = radial. Toda a geometria é calculada em C++.
 */
data class Guide(
    val kind: GuideKind,
    val cx: Float, val cy: Float,
    val a: Float = 100f, val b: Float = 100f,
    val rot: Float = 0f,
    val count: Int = 2,
) {
    private fun params() = floatArrayOf(kind.code.toFloat(), cx, cy, a, b, rot, count.toFloat())

    /** Ponto do contorno mais próximo: devolve (x, y, distância). */
    fun snap(x: Float, y: Float): FloatArray = FloatArray(3).also { NativeGuides.nGuideSnap(params(), x, y, it) }

    /** Cópias espelhadas de [xy] (x, y seguidos, [n] pontos), uma cópia a seguir à outra. Vazio se não for espelho. */
    fun mirror(xy: FloatArray, n: Int): FloatArray = if (kind != GuideKind.MIRROR) FloatArray(0) else NativeGuides.nGuideMirror(params(), xy, n)
}

object AssistShapes {
    /** Contorno (x, y seguidos) da forma do arrasto de (x0, y0) a (x1, y1). */
    fun outline(shape: AssistShape, x0: Float, y0: Float, x1: Float, y1: Float, step: Float = 4f): FloatArray =
        NativeGuides.nShapeFromDrag(shape.code, x0, y0, x1, y1, step)
}

/** Ponte JNI das réguas (studio_guides_jni.cpp). [params] = kind, cx, cy, a, b, rot, count. */
object NativeGuides {
    init {
        val path = System.getProperty("studio.native.path")
        if (path != null) System.load(path) else System.loadLibrary("animation_engine")
    }

    @JvmStatic external fun nGuideSnap(params: FloatArray, x: Float, y: Float, out: FloatArray)
    @JvmStatic external fun nGuideMirror(params: FloatArray, xy: FloatArray, n: Int): FloatArray
    @JvmStatic external fun nShapeFromDrag(kind: Int, x0: Float, y0: Float, x1: Float, y1: Float, step: Float): FloatArray
}

/** Ponte JNI dos toques com pontas naturais (studio_nib.hpp). */
object NativeNib {
    init {
        val path = System.getProperty("studio.native.path")
        if (path != null) System.load(path) else System.loadLibrary("animation_engine")
    }

    @JvmStatic external fun nGenNib(xy: FloatArray, pr: FloatArray, tm: FloatArray, n: Int, params: FloatArray): FloatArray
}
