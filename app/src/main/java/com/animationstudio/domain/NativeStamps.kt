package com.animationstudio.domain

/**
 * Ponte JNI dos carimbos procedurais (studio_stamps.hpp): as 13 formas (luz suave, erva fina, folhagem, feto, tufo, mancha,
 * fumo, brilhos, círculo, leque, tufo grande, pata) nascem em código C++, sem imagens. Aqui só se chama o motor.
 */
object NativeStamps {
    init {
        val path = System.getProperty("studio.native.path")
        if (path != null) System.load(path) else System.loadLibrary("animation_engine")
    }

    const val GLOW_SOFT = 0
    const val GRASS_THIN = 1
    const val FOLIAGE = 2
    const val FROND = 3
    const val TUFT = 4
    const val BLOB_ROUGH = 5
    const val SMOKE = 6
    const val GLOW_SMALL = 7
    const val GLOW_BIG = 8
    const val DISC = 9
    const val FAN = 10
    const val TUFT_BIG = 11
    const val PAW = 12
    const val COUNT = 13

    /** Máscara de alfa quadrada [size]x[size] (bytes 0..255) da forma [kind]. */
    @JvmStatic external fun nGenerate(kind: Int, size: Int, seed: Int): ByteArray

    /** Traço inteiro numa imagem de alfa: [largura, altura, bits(x), bits(y), bits(escala), ARGB...]; vazio se nada. Mesmos params de nPlace. */
    @JvmStatic external fun nRaster(pts: FloatArray, n: Int, params: FloatArray): IntArray

    /** params: kind, tamanho, espaçamento, variação de tamanho, variação de rotação, dispersão, alfa, seguir caminho (0/1), semente. */
    @JvmStatic external fun nPlace(pts: FloatArray, n: Int, params: FloatArray): FloatArray
}
