package com.animationstudio.ui

import android.graphics.Bitmap
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Rect
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.Paint
import androidx.compose.ui.graphics.asAndroidBitmap
import androidx.compose.ui.graphics.drawscope.CanvasDrawScope
import androidx.compose.ui.graphics.drawscope.withTransform
import androidx.compose.ui.unit.Density
import androidx.compose.ui.unit.LayoutDirection
import com.animationstudio.domain.Affine
import com.animationstudio.domain.BrushStroke
import com.animationstudio.domain.FillRegion
import com.animationstudio.domain.ImageData
import com.animationstudio.domain.ImageSource
import com.animationstudio.domain.Lasso
import com.animationstudio.domain.NativeSelect
import com.animationstudio.domain.Point
import com.animationstudio.domain.Project
import java.io.ByteArrayOutputStream
import androidx.compose.ui.graphics.Canvas as GfxCanvas
import kotlin.math.ceil
import kotlin.math.floor
import kotlin.math.max
import kotlin.math.min

/** Resultado de levantar uma seleção: a imagem flutuante e o elemento que apaga a região original. */
internal class LiftResult(val image: ImageData, val eraser: BrushStroke)

/**
 * Renderiza os traços da camada à escala [k] (píxeis por unidade da folha) na caixa (x0, y0, mw/k, mh/k) da folha.
 * O desenho da camada é vetorial, por isso a seleção é renderizada a 2 a 4 píxeis por unidade, e não a 1×.
 */
private fun renderLayerBox(
    strokes: List<BrushStroke>, sw: Int, sh: Int, x0: Int, y0: Int, mw: Int, mh: Int, k: Int,
): ImageBitmap {
    val kf = k.toFloat()
    val bmp = ImageBitmap(mw, mh)
    ImageScale.with(kf) {
        CanvasDrawScope().draw(Density(1f), LayoutDirection.Ltr, GfxCanvas(bmp), Size(mw.toFloat(), mh.toFloat())) {
            // p' = k · (p − origem): primeiro desloca, depois amplia (a última chamada aplica-se primeiro).
            withTransform({ scale(kf, kf, Offset.Zero); translate(-x0.toFloat(), -y0.toFloat()) }) {
                drawContext.canvas.saveLayer(Rect(0f, 0f, sw.toFloat(), sh.toFloat()), Paint())
                drawElements(strokes, null, false)
                drawContext.canvas.restore()
            }
        }
    }
    return bmp
}

/**
 * Levanta o que a máscara cobre. A máscara ([mask], na grelha da caixa x0,y0,bw·k × bh·k) é a mesma para os dois lados:
 *  - a imagem levantada fica só com os píxeis dentro da máscara;
 *  - a borracha que retira a região original apaga exatamente essas mesmas células.
 * Assim a imagem e o buraco são complementares: sem seleção movida, o resultado é igual ao desenho original
 * (sem fio claro nem rebordo duplicado nas bordas). Devolve null se a região está vazia. Chamar fora da thread principal.
 */
private fun liftCore(
    project: Project, layerId: Long, sw: Int, sh: Int, x0: Int, y0: Int, bw: Int, bh: Int, k: Int, mask: BooleanArray,
): LiftResult? {
    val layer = project.layers.firstOrNull { it.id == layerId } ?: return null
    val strokes = layer.drawingAt(project.currentFrameId)?.strokes ?: return null
    val kf = k.toFloat()
    val mw = bw * k
    val mh = bh * k
    val bmp = renderLayerBox(strokes, sw, sh, x0, y0, mw, mh, k)

    val abmp: Bitmap = bmp.asAndroidBitmap()
    val px = IntArray(mw * mh)
    abmp.getPixels(px, 0, mw, 0, 0, mw, mh)
    var any = false
    for (i in px.indices) {
        if (mask[i]) {
            if ((px[i] ushr 24) != 0) any = true
        } else {
            px[i] = 0
        }
    }
    if (!any) return null
    abmp.setPixels(px, 0, mw, 0, 0, mw, mh)

    val png = ByteArrayOutputStream()
    abmp.compress(Bitmap.CompressFormat.PNG, 100, png)
    val source = ImageSource(png.toByteArray(), mw, mh)
    // O bitmap já está pronto: evita descodificar o PNG logo a seguir (a seleção aparece mais depressa).
    source.cache = bmp

    val region = FillRegion.encode(mask, mw, mh, x0 * k, y0 * k, 1f / kf)
    return LiftResult(
        ImageData(source, Affine(1f / kf, 0f, 0f, 1f / kf, x0.toFloat(), y0.toFloat())),
        BrushStroke(emptyList(), 0xFF000000.toInt(), 0f, erase = true, fill = region),
    )
}

/** Laço pixel a pixel, sem perda de qualidade (ver [liftCore]). A máscara do polígono vem de [Lasso.rasterize]. */
internal fun liftSelection(
    project: Project,
    layerId: Long,
    sw: Int,
    sh: Int,
    polygon: List<Point>,
    zoom: Float = StudioRender.view.scale,
): LiftResult? {
    if (polygon.size < 3) return null
    val x0 = max(0, floor(polygon.minOf { it.x }).toInt())
    val y0 = max(0, floor(polygon.minOf { it.y }).toInt())
    val x1 = min(sw, ceil(polygon.maxOf { it.x }).toInt())
    val y1 = min(sh, ceil(polygon.maxOf { it.y }).toInt())
    val bw = x1 - x0
    val bh = y1 - y0
    if (bw < 2 || bh < 2) return null
    val k = Lasso.supersample(bw, bh, zoom)
    return liftCore(project, layerId, sw, sh, x0, y0, bw, bh, k, Lasso.rasterize(polygon, x0, y0, bw, bh, k))
}

/** Caixa da máscara em unidades inteiras da folha e recorte da máscara a essa caixa (alinhada às células de [k]). */
private class MaskBox(val x0: Int, val y0: Int, val bw: Int, val bh: Int, val crop: BooleanArray)

private fun maskBox(mask: ByteArray, mw: Int, mh: Int, k: Int): MaskBox? {
    val b = NativeSelect.nBounds(mask, mw, mh)
    if (b[4] == 0) return null
    val x0 = b[0] / k
    val y0 = b[1] / k
    val x1 = (b[2] + k - 1) / k
    val y1 = (b[3] + k - 1) / k
    val bw = x1 - x0
    val bh = y1 - y0
    if (bw < 1 || bh < 1) return null
    val c = NativeSelect.nCrop(mask, mw, mh, x0 * k, y0 * k, x1 * k, y1 * k)
    if (c.size != bw * k * bh * k) return null
    return MaskBox(x0, y0, bw, bh, BooleanArray(c.size) { c[it].toInt() != 0 })
}

/** Levanta a seleção por máscara (retângulo, elipse, laço, varinha, somas/subtrações) da camada. Fora da thread principal. */
internal fun liftMask(project: Project, layerId: Long, sw: Int, sh: Int, mask: ByteArray, mw: Int, mh: Int, k: Int): LiftResult? {
    val b = maskBox(mask, mw, mh, k) ?: return null
    return liftCore(project, layerId, sw, sh, b.x0, b.y0, b.bw, b.bh, k, b.crop)
}

/** Borracha que apaga o que a máscara cobre (sem levantar). Null se a máscara está vazia. */
internal fun eraserForMask(mask: ByteArray, mw: Int, mh: Int, k: Int): BrushStroke? {
    val b = maskBox(mask, mw, mh, k) ?: return null
    val region = FillRegion.encode(b.crop, b.bw * k, b.bh * k, b.x0 * k, b.y0 * k, 1f / k.toFloat())
    return BrushStroke(emptyList(), 0xFF000000.toInt(), 0f, erase = true, fill = region)
}

/** Píxeis ARGB da camada (frame atual) na folha inteira à escala [k], para a varinha mágica. Fora da thread principal. */
internal fun renderLayerPixels(project: Project, layerId: Long, sw: Int, sh: Int, k: Int): IntArray? {
    val layer = project.layers.firstOrNull { it.id == layerId } ?: return null
    val mw = sw * k
    val mh = sh * k
    val strokes = layer.drawingAt(project.currentFrameId)?.strokes ?: return IntArray(mw * mh)
    val bmp = renderLayerBox(strokes, sw, sh, 0, 0, mw, mh, k)
    val px = IntArray(mw * mh)
    bmp.asAndroidBitmap().getPixels(px, 0, mw, 0, 0, mw, mh)
    return px
}

/** Fração (0..1) da folha ocupada por um preenchimento. */
internal fun fillCoverage(s: BrushStroke, sw: Int, sh: Int): Float {
    val f = s.fill ?: return 0f
    var on = 0L
    var state = false
    for (r in f.runs) {
        if (state) on += r
        state = !state
    }
    val area = on.toFloat() * f.unit * f.unit
    return area / (sw.toFloat() * sh.toFloat())
}
