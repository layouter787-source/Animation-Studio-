package com.animationstudio.domain

/**
 * Vista do canvas em C++ (studio_view.hpp): pirâmide de mips por camada e composição do ecrã a partir dos mesmos pixéis.
 * Mudar o zoom só muda de nível de mip; não há segunda imagem para trocar. As camadas são as de [NativeCanvas].
 * Cores como 0xRRGGBB; o resultado vem em ARGB opaco, pronto para um Bitmap.
 */
object NativeView {
    init {
        val path = System.getProperty("studio.native.path")
        if (path != null) System.load(path) else System.loadLibrary("animation_engine")
    }

    /** Actualiza os mips do retângulo alterado [x0,y0,x1,y1) de uma camada (cria-os na primeira chamada). */
    @JvmStatic external fun nRefresh(layer: Long, x0: Int, y0: Int, x1: Int, y1: Int)
    /** Esquece os mips de uma camada (chamar antes de a destruir). */
    @JvmStatic external fun nDrop(layer: Long)
    /** ecrã = folha * scale + (ox, oy). Devolve o nível de mip usado, ou -1 se não houver camadas. */
    @JvmStatic external fun nCompose(layers: LongArray, opacity: FloatArray, bg: Int, outside: Int, scale: Float, ox: Float, oy: Float, w: Int, h: Int, out: IntArray): Int

    fun compose(layers: LongArray, opacity: FloatArray, bg: Int, outside: Int, scale: Float, ox: Float, oy: Float, w: Int, h: Int): IntArray? {
        val out = IntArray(w * h)
        return if (nCompose(layers, opacity, bg, outside, scale, ox, oy, w, h, out) >= 0) out else null
    }
}
