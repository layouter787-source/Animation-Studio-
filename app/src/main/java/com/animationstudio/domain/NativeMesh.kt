package com.animationstudio.domain

/**
 * Ponte JNI da ferramenta Mesh (studio_mesh.hpp): Draw Mesh (contorno à mão), Generate Mesh (automática, com Point Spacing),
 * Smudge Mesh (arrastar pontos com tamanho e força), Cut Mesh, keyframes de malha por frame e imagem deformada.
 * Os keyframes de malha avisam o motor híbrido (NativeRig). Toda a lógica é do C++. Chamar de um fio de fundo.
 */
object NativeMesh {
    init {
        val path = System.getProperty("studio.native.path")
        if (path != null) System.load(path) else System.loadLibrary("animation_engine")
    }

    @JvmStatic external fun nClear(layer: Long)
    @JvmStatic external fun nOutline(layer: Long, xy: FloatArray, n: Int, spacing: Float): Int
    @JvmStatic external fun nGenerate(layer: Long, argb: IntArray, w: Int, h: Int, spacing: Float): Int
    @JvmStatic external fun nSmudge(layer: Long, cx: Float, cy: Float, r: Float, strength: Float, dx: Float, dy: Float): Int
    @JvmStatic external fun nCut(layer: Long, x0: Float, y0: Float, x1: Float, y1: Float): Int
    @JvmStatic external fun nReset(layer: Long)
    @JvmStatic external fun nKey(layer: Long, frame: Int): Boolean
    @JvmStatic external fun nRemoveKey(layer: Long, frame: Int): Boolean
    @JvmStatic external fun nPose(layer: Long, frame: Int): Boolean
    @JvmStatic external fun nWarp(layer: Long, argb: IntArray, w: Int, h: Int): IntArray?
    @JvmStatic external fun nPoints(layer: Long): FloatArray
    @JvmStatic external fun nTriangles(layer: Long): IntArray
    @JvmStatic external fun nToText(layer: Long): ByteArray
    @JvmStatic external fun nFromText(layer: Long, text: ByteArray): Boolean
    /** Skinning: põe a malha na pose dos ossos do layer (NativeRig) no frame dado. */
    @JvmStatic external fun nSkin(layer: Long, frame: Int): Boolean

    /** Draw Mesh: [xy] = contorno x0,y0,x1,y1,... Devolve o nº de pontos (0 = contorno inválido). */
    fun drawMesh(layer: Long, xy: FloatArray, spacing: Float): Int = nOutline(layer, xy, xy.size / 2, spacing)

    /** Generate Mesh a partir dos pixels ARGB do desenho. */
    fun generateMesh(layer: Long, argb: IntArray, w: Int, h: Int, spacing: Float): Int = nGenerate(layer, argb, w, h, spacing)

    fun toText(layer: Long): String = String(nToText(layer), Charsets.UTF_8)
    fun fromText(layer: Long, text: String): Boolean = nFromText(layer, text.toByteArray(Charsets.UTF_8))
}
