package com.animationstudio.ui

import android.graphics.Bitmap
import androidx.compose.ui.graphics.asImageBitmap
import com.animationstudio.domain.BrushLibrary
import com.animationstudio.domain.BrushStroke
import com.animationstudio.domain.NativeStamps

/**
 * Pincéis de carimbo procedural (ver ProcBrushes): o C++ (studio_stamps.hpp) gera as formas e junta o traço todo numa só
 * imagem branca com alfa; o Render.kt pinta-a com a cor atual, por isso a cor escolhida vale sempre. Aqui só se preparam
 * os parâmetros e se converte o resultado.
 */
internal object ProcStamps {
    const val PREFIX = "proc:"
    private const val MAX_POINTS = 6000

    /** Chave do pincel procedural [brushId] ("proc:<id>"), ou null se não é um. */
    fun find(brushId: String): String? {
        val p = BrushLibrary.byIdOrNull(brushId) ?: return null
        return if (p.proc >= 0 && p.id == brushId) PREFIX + brushId else null
    }

    fun render(key: String, s: BrushStroke): AnimBrushImage? {
        val preset = BrushLibrary.byIdOrNull(key.removePrefix(PREFIX)) ?: return null
        val src = s.points
        if (src.isEmpty() || preset.proc < 0) return null
        val step = maxOf(1, (src.size + MAX_POINTS - 1) / MAX_POINTS)
        val n = (src.size + step - 1) / step
        val flat = FloatArray(n * 3)
        var k = 0
        var i = 0
        while (i < src.size && k < n) {
            flat[3 * k] = src[i].x
            flat[3 * k + 1] = src[i].y
            flat[3 * k + 2] = src[i].p.coerceIn(0f, 1f)
            k++
            i += step
        }
        // Semente só do ponto inicial: o traço em curso não muda de aspeto a cada ponto novo.
        val seed = src[0].x.toBits() * 31 + src[0].y.toBits()
        val params = floatArrayOf(
            preset.proc.toFloat(), maxOf(1f, s.width), preset.spacing, preset.sizeJitter, preset.rotJitter, preset.scatter,
            1f, if (preset.follow) 1f else 0f, (seed and 0x7FFFFF).toFloat(),
        )
        val data = try {
            NativeStamps.nRaster(flat, k, params)
        } catch (e: UnsatisfiedLinkError) {
            return null
        }
        if (data.size < 6) return null
        val w = data[0]
        val h = data[1]
        if (w <= 0 || h <= 0 || data.size < 5 + w * h) return null
        val bmp = Bitmap.createBitmap(data, 5, w, w, h, Bitmap.Config.ARGB_8888)
        return AnimBrushImage(bmp.asImageBitmap(), Float.fromBits(data[2]), Float.fromBits(data[3]), Float.fromBits(data[4]))
    }
}
