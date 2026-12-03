package com.animationstudio.ui

import android.graphics.Bitmap
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asImageBitmap
import com.animationstudio.domain.NativeStudio
import com.animationstudio.domain.Stamp

/** Imagem de opacidade (branco com alfa) de um traço de toques, com o sítio e a resolução onde se desenha. */
internal class DabImage(val bmp: ImageBitmap, val w: Int, val h: Int, val x0: Float, val y0: Float, val res: Float)

/**
 * Toques de pincel (lápis, cerdas, aerógrafo) desenhados no C++ (studio_dabs.hpp) numa só imagem, em vez de uma imagem do
 * ecrã por toque. O custo fica limitado (ver o comentário do C++), por isso um pincel grande ou com textura já não trava.
 *  - Traços acabados: a imagem fica numa cache com limite de memória ([MAX_BYTES]); a mais antiga sai primeiro.
 *  - Traço em curso: refaz-se a cada imagem do ecrã, num anel de [LIVE_SLOTS] bitmaps reutilizados (sem alocar de cada vez);
 *    com orçamento menor, para o dedo não esperar.
 */
internal object DabRaster {
    /** Falso se o motor nativo não está disponível: o desenho volta ao caminho antigo. */
    @Volatile var available = true
        private set

    private const val MAX_BYTES = 96L * 1024L * 1024L
    private const val LIVE_SLOTS = 3
    private const val MARGIN = 4

    private val cache = LinkedHashMap<Any, DabImage>(16, 0.75f, true)
    private var cacheBytes = 0L

    private val liveBmps = arrayOfNulls<Bitmap>(LIVE_SLOTS)
    private var liveNext = 0
    private var liveBuf = IntArray(0)
    private var edgeClear = IntArray(0)

    /** Esquece a imagem em cache de um traço (já está na imagem da camada): liberta a memória e a referência ao traço. */
    fun release(owner: Any) {
        synchronized(this) {
            val img = cache.remove(owner) ?: return
            cacheBytes -= bytes(img)
        }
    }

    private fun bytes(i: DabImage) = i.w.toLong() * i.h.toLong() * 4L

    /**
     * [owner] identifica o traço acabado (para a cache); nulo = não guardar. [live] = traço em curso.
     * [kind]: 0 toques redondos com a dureza [hardness]; 1 cerdas.
     */
    fun render(
        owner: Any?,
        dabs: List<Stamp>,
        kind: Int,
        hardness: Float,
        flow: Float,
        bristle: Float,
        variant: Int,
        grain: Float,
        tex: FloatArray?,
        live: Boolean,
    ): DabImage? {
        if (!available || dabs.isEmpty()) return null
        if (!live && owner != null) {
            synchronized(this) { cache[owner] }?.let { return it }
        }
        val n = dabs.size
        val flat = FloatArray(n * 5)
        for (i in 0 until n) {
            val d = dabs[i]
            flat[5 * i] = d.x
            flat[5 * i + 1] = d.y
            flat[5 * i + 2] = d.size
            flat[5 * i + 3] = d.rotation
            flat[5 * i + 4] = d.alpha
        }
        try {
            val plan = FloatArray(5)
            if (!NativeStudio.nDabPlan(flat, n, live, plan)) return null
            val w = plan[2].toInt()
            val h = plan[3].toInt()
            if (w <= 0 || h <= 0) return null
            val image = if (live) renderLive(flat, n, plan, w, h, kind, hardness, flow, bristle, variant, grain, tex)
            else {
                val px = IntArray(w * h)
                NativeStudio.nDabRender(flat, n, plan, kind, hardness, flow, bristle, variant, grain, tex, px)
                val bmp = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888)
                bmp.setPixels(px, 0, w, 0, 0, w, h)
                DabImage(bmp.asImageBitmap(), w, h, plan[0], plan[1], plan[4])
            }
            if (!live && owner != null) {
                synchronized(this) {
                    cache[owner] = image
                    cacheBytes += bytes(image)
                    val it = cache.entries.iterator()
                    while (cacheBytes > MAX_BYTES && it.hasNext()) {
                        val e = it.next()
                        if (e.value === image) continue
                        cacheBytes -= bytes(e.value)
                        it.remove()
                    }
                }
            }
            return image
        } catch (e: UnsatisfiedLinkError) {
            available = false
            return null
        }
    }

    @Synchronized
    private fun renderLive(
        flat: FloatArray, n: Int, plan: FloatArray, w: Int, h: Int, kind: Int, hardness: Float, flow: Float, bristle: Float,
        variant: Int, grain: Float, tex: FloatArray?,
    ): DabImage {
        if (liveBuf.size < w * h) liveBuf = IntArray(maxOf(w * h, liveBuf.size * 3 / 2))
        NativeStudio.nDabRender(flat, n, plan, kind, hardness, flow, bristle, variant, grain, tex, liveBuf)
        val slot = liveNext
        liveNext = (liveNext + 1) % LIVE_SLOTS
        var bmp = liveBmps[slot]
        if (bmp == null || bmp.width < w + MARGIN || bmp.height < h + MARGIN) {
            // Cresce em degraus de 128 px para não realocar a cada imagem do ecrã (+MARGIN: sobra sempre uma faixa vazia).
            val bw = (w + MARGIN + 127) / 128 * 128
            val bh = (h + MARGIN + 127) / 128 * 128
            bmp = Bitmap.createBitmap(bw, bh, Bitmap.Config.ARGB_8888)
            liveBmps[slot] = bmp
        }
        bmp.setPixels(liveBuf, 0, w, 0, 0, w, h)
        // O bitmap é reutilizado: fora de w*h ficam píxeis de traços antigos. O filtro do ecrã (com mipmaps) lê vários píxeis
        // além do bordo da imagem, o que desenhava um retângulo ténue a contornar o traço (a "caixa"), sobretudo nos lápis
        // e carvões (muita textura). Limpa uma faixa de MARGIN píxeis à direita e em baixo, e a linha de fundo inteira.
        if (edgeClear.size < (maxOf(w, h) + MARGIN) * MARGIN) edgeClear = IntArray((maxOf(w, h) + MARGIN) * MARGIN)
        bmp.setPixels(edgeClear, 0, MARGIN, w, 0, MARGIN, h + MARGIN)
        bmp.setPixels(edgeClear, 0, w, 0, h, w, MARGIN)
        return DabImage(bmp.asImageBitmap(), w, h, plan[0], plan[1], plan[4])
    }
}
