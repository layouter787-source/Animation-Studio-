package com.animationstudio.ui

import android.graphics.Bitmap
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Rect
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.BlendMode
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.ColorFilter
import androidx.compose.ui.graphics.FilterQuality
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.ImageShader
import androidx.compose.ui.graphics.Matrix
import androidx.compose.ui.graphics.Paint
import androidx.compose.ui.graphics.PaintingStyle
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.ShaderBrush
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.StrokeJoin
import androidx.compose.ui.graphics.TileMode
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.graphics.drawscope.CanvasDrawScope
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.DrawTransform
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.drawscope.clipRect
import androidx.compose.ui.graphics.drawscope.withTransform
import androidx.compose.ui.graphics.lerp
import androidx.compose.ui.graphics.toArgb
import androidx.compose.ui.unit.Density
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.IntSize
import androidx.compose.ui.unit.LayoutDirection
import com.animationstudio.domain.BrushDynamics
import com.animationstudio.domain.BrushKind
import com.animationstudio.domain.BrushLibrary
import com.animationstudio.domain.BrushPreset
import com.animationstudio.domain.BrushStroke
import com.animationstudio.domain.FillRegion
import com.animationstudio.domain.GrainKind
import com.animationstudio.domain.ImageData
import com.animationstudio.domain.LayerKind
import com.animationstudio.domain.Nature
import com.animationstudio.domain.Point
import com.animationstudio.domain.Project
import com.animationstudio.domain.Stamp
import com.animationstudio.domain.StampGeometry
import com.animationstudio.domain.StampShape
import com.animationstudio.domain.InkOutline
import com.animationstudio.domain.StrokeGeometry
import com.animationstudio.domain.bounds
import java.util.concurrent.ConcurrentHashMap
import androidx.compose.ui.graphics.Canvas as GfxCanvas
import kotlin.math.PI
import kotlin.math.abs
import kotlin.math.ceil
import kotlin.math.cos
import kotlin.math.floor
import kotlin.math.hypot
import kotlin.math.max
import kotlin.math.min
import kotlin.math.roundToInt
import kotlin.math.sin

// ---------------------------------------------------------------------------------------------
// Traços. Motores: contínuo (espessura uniforme, pontas redondas), lápis realista (grafite que se acumula, borda
// esfumada, pontas esbatidas), toques suaves (aerógrafo/aguarela), cerdas (óleo, acrílico, leque: toques com padrão
// de cerdas rodado pela direção do traço), pincéis importados de PNG (linha uniforme com a textura do PNG), linhas
// paralelas (borrachas de cerdas), carimbos (motor mantido, sem pincéis na biblioteca) e textura procedural aplicada
// por cima (papel, tela, madeira, pedra, nuvem, couro, areia, grunge, metal, concreto).
// A borracha NUNCA pinta de branco: usa composição DstOut (remove a opacidade do que existe na camada).
//
// DESEMPENHO E NITIDEZ: no editor, cada camada de cada frame é rasterizada UMA vez para uma imagem (ver [rasterFor]) e
// o ecrã só junta essas imagens. Isso só se usa enquanto a folha não está ampliada para além da resolução da imagem:
// com mais zoom volta o desenho vetorial (sempre nítido, sem pixelização nem desfoque), e só se desenha o que está
// dentro do ecrã. O TRAÇO EM CURSO de pincéis de toques (lápis, cerdas, suaves) mostra sempre os toques verdadeiros:
// os que já estão assentes ficam numa imagem do traço e só se desenham os novos (ver [drawLiveStroke]). As
// exportações e o balde usam sempre o desenho vetorial completo.
// ---------------------------------------------------------------------------------------------

private class InkPass(val width: Float, val alpha: Float, val body: Path?, val polys: List<Path>, val tips: List<Pair<Offset, Float>>)

private class LineRender(val path: Path, val width: Float, val alpha: Float)

/** Grupo de carimbos com a mesma cor: [fixed] (castanho do tronco) ou a cor do utilizador com o tom [shade]. */
private class TintBucket(val path: Path, val alpha: Float, val shade: Float, val fixed: Color?)

private class InkRender(
    val passes: List<InkPass>,
    val stampBuckets: List<Pair<Float, Path>>?,
    val dabs: List<Stamp>?,
    val dabHardness: Float,
    val dabFlow: Float,
    val lines: List<LineRender>?,
    val grain: Float,
    val grainKind: GrainKind,
    /** Contraste das cerdas (0 = toques redondos normais). */
    val bristle: Float = 0f,
    val bristleVariant: Int = 0,
    /** Carimbos da natureza com várias cores (árvore, galho, relva). */
    val tinted: List<TintBucket>? = null,
    /** Pincel importado de PNG: faixa que segue o traço com a imagem esticada uma só vez (sem repetição). */
    val strip: TexStrip? = null,
    /** Toques calculados pelo libmypaint (11 valores por toque). */
    val myDabs: FloatArray? = null,
) {
    /** Verdadeiro quando os toques foram desenhados pelo C++ já com a textura: não se aplica a textura outra vez. */
    @Volatile var grainBaked = false
}

/** Marca o traço em curso (por fio de execução): a ponta do fim só se forma quando a caneta levanta. */
private object LiveInk {
    val on = ThreadLocal<Boolean>()
    fun isOn() = on.get() == true
}

private val dabCache = ConcurrentHashMap<Int, ImageBitmap>()
private val bristleCache = ConcurrentHashMap<Int, ImageBitmap>()
private val grainCache = ConcurrentHashMap<Int, ImageBitmap>()
private val textureCache = ConcurrentHashMap<GrainKind, FloatArray>()

/** A borracha é um pouco maior que o traço: come o fio de anti-aliasing que ficava como "marca" da área apagada. */
private const val ERASER_BLEED = 1f

private val BrownA = Color(0xFF6B4A2B)
private val BrownB = Color(0xFF553820)
private val BarkDark = Color(0xFF3A2414)

/**
 * Gera todas as texturas de papel/pedra/madeira… em segundo plano. Chamado ao arrancar a app, para que o primeiro
 * traço com textura não bloqueie o ecrã (a geração das texturas celulares demora algumas centenas de ms).
 */
internal fun warmUpTextures() {
    Thread {
        for (k in GrainKind.values()) textureData(k)
    }.apply { isDaemon = true; name = "texture-warmup" }.start()
}

// ---------------------------------------------------------------------------------------------
// Cache raster por camada
// ---------------------------------------------------------------------------------------------

/** Imagem da camada [strokes] (a mesma lista de traços, por identidade) com o tamanho da folha [sw]×[sh]. */
private class LayerRaster(val strokes: List<BrushStroke>, val sw: Int, val sh: Int, val bmp: ImageBitmap)

/** Lado maior da imagem de cada camada (folhas maiores são reduzidas: Full HD fica 1:1, 4K e 8K ficam em 1920). */
private const val RASTER_MAX_SIDE = 1920

/** Lado maior das imagens em cache durante a reprodução: Full HD cai de 1920 para 1280 (2,25× menos memória e tempo por frame). */
private const val RASTER_PLAY_SIDE = 1280

private fun rasterMaxSide(): Int = if (StudioRender.playing) RASTER_PLAY_SIDE else RASTER_MAX_SIDE

/** Escala da imagem em cache: reduz folhas grandes ([up] falso) ou, para o rig, sobreamostra até [side] (ver [rigSide]). */
private fun rasterScale(sw: Int, sh: Int, side: Int, up: Boolean): Float {
    val k = side / max(sw, sh).toFloat()
    return if (up) k else min(1f, k)
}

private fun rasterWidth(sw: Int, sh: Int, side: Int = rasterMaxSide(), up: Boolean = false): Int = max(1, (sw * rasterScale(sw, sh, side, up)).roundToInt())

/**
 * Imagem do desenho de bind que os ossos deformam: sobreamostrada (até 2× e 3072 px) e independente da reprodução, porque a
 * malha estica e reduz esta imagem e uma imagem em 1:1 ficava mole/pixelizada depois de deformada.
 */
private fun rigSide(sw: Int, sh: Int): Int = min(3072, 2 * max(sw, sh))

/** Memória máxima das imagens em cache (as menos usadas saem primeiro): 3/4 do limite da app (o manifesto pede heap grande), entre 192 e 448 MB. */
private val RASTER_MAX_BYTES: Long = (Runtime.getRuntime().maxMemory() * 3L / 4L).coerceIn(192L * 1024L * 1024L, 448L * 1024L * 1024L)

private val rasterCache = LinkedHashMap<Long, LayerRaster>(16, 0.75f, true)

private fun rasterBytes(r: LayerRaster): Long = r.bmp.width.toLong() * r.bmp.height.toLong() * 4L

private fun renderRaster(strokes: List<BrushStroke>, sw: Int, sh: Int, base: LayerRaster?, side: Int, up: Boolean): LayerRaster {
    val k = rasterScale(sw, sh, side, up)
    val rw = max(1, (sw * k).roundToInt())
    val rh = max(1, (sh * k).roundToInt())
    // Ao acrescentar um traço, desenha-se direto na imagem anterior (sem criar outra de ~8 MB e copiar a antiga a cada traço:
    // isso enchia a memória e fazia o GC engasgar o app depois de algum tempo de uso). A imagem antiga deixa de ser usada
    // porque a cache passa a guardar esta.
    val reuse = base != null && base.bmp.width == rw && base.bmp.height == rh
    val bmp = if (reuse) base!!.bmp else ImageBitmap(rw, rh)
    val canvas = GfxCanvas(bmp)
    // A escala real desta imagem decide que versão reduzida das imagens (seleções do laço) se usa ao desenhá-las.
    ImageScale.with(rw / sw.toFloat()) {
        CanvasDrawScope().draw(Density(1f), LayoutDirection.Ltr, canvas, Size(rw.toFloat(), rh.toFloat())) {
            if (reuse) {
                withTransform({ scale(rw / sw.toFloat(), rh / sh.toFloat(), Offset.Zero) }) {
                    clipRect(0f, 0f, sw.toFloat(), sh.toFloat()) { drawElement(strokes.last(), null, true) }
                }
            } else {
                withTransform({ scale(rw / sw.toFloat(), rh / sh.toFloat(), Offset.Zero) }) {
                    clipRect(0f, 0f, sw.toFloat(), sh.toFloat()) { drawElements(strokes, null, true) }
                }
            }
        }
    }
    // O resultado já está na imagem da camada: os dados de desenho de cada traço (milhares de toques por traço de lápis)
    // não precisam de ficar na memória. Se a camada for refeita (desfazer…), reconstroem-se.
    if (reuse) releaseInk(strokes.last()) else for (s in strokes) releaseInk(s)
    return LayerRaster(strokes, sw, sh, bmp)
}

// ---------------------------------------------------------------------------------------------
// Imagem da zona visível (zoom acima de 100%)
// ---------------------------------------------------------------------------------------------

/**
 * Parte da folha ([x],[y],[w],[h], em unidades da folha) desenhada à escala [scale] (píxeis por unidade). Acima de 100% de zoom a
 * imagem em cache da folha inteira ficaria pixelizada e o desenho passava a vetor a cada imagem do ecrã (traços, texturas, carimbos
 * de todos os pincéis, a cada gesto), o que travava a app. Agora só a zona visível (com margem) é desenhada à escala do zoom, uma vez,
 * e a seguir mostra-se como imagem; refaz-se apenas quando o zoom muda bastante ou o ecrã sai da margem.
 */
private class ViewRaster(
    val strokes: List<BrushStroke>, val sw: Int, val sh: Int,
    val x: Float, val y: Float, val w: Float, val h: Float, val scale: Float, val bmp: ImageBitmap,
)

private val viewRasterCache = LinkedHashMap<Long, ViewRaster>(8, 0.75f, true)

/**
 * Imagem do zoom em construção, feita aos poucos: cada imagem do ecrã desenha traços durante [VIEW_SLICE_NS] e continua na seguinte,
 * em vez de bloquear o ecrã 1 a 3 segundos. Enquanto não está pronta mostra-se a imagem da folha (mais mole mas instantânea).
 * Tudo na thread principal (a cache dos traços e as pincéis da AnimBrush não são seguros para várias threads).
 */
private class ViewBuild(
    val strokes: List<BrushStroke>, val sw: Int, val sh: Int,
    val x: Float, val y: Float, val w: Float, val h: Float, val scale: Float,
) {
    val bmp = ImageBitmap(max(1, ceil(w * scale).toInt()), max(1, ceil(h * scale).toInt()))
    val kx = bmp.width / w
    val ky = bmp.height / h
    var next = 0
    val done: Boolean get() = next >= strokes.size
}

private val viewBuilds = HashMap<Long, ViewBuild>()
private const val VIEW_SLICE_NS = 10_000_000L

/** Verdadeiro se a última chamada de [viewRasterFor] devolveu a imagem completa para a vista atual. */
private var viewReady = false

private fun stepViewBuild(b: ViewBuild, budgetNs: Long) {
    val t0 = System.nanoTime()
    ImageScale.with(b.kx) {
        CanvasDrawScope().draw(Density(1f), LayoutDirection.Ltr, GfxCanvas(b.bmp), Size(b.bmp.width.toFloat(), b.bmp.height.toFloat())) {
            withTransform({ scale(b.kx, b.ky, Offset.Zero); translate(-b.x, -b.y) }) {
                clipRect(0f, 0f, b.sw.toFloat(), b.sh.toFloat()) {
                    while (b.next < b.strokes.size) {
                        val s = b.strokes[b.next]
                        drawElement(s, null, true)
                        releaseInk(s)
                        b.next++
                        if (System.nanoTime() - t0 > budgetNs) break
                    }
                }
            }
        }
    }
}
private const val VIEW_RASTER_MAX_PIXELS = 8_000_000.0
private const val VIEW_RASTER_MAX_BYTES = 160L * 1024L * 1024L

private fun renderViewRaster(
    strokes: List<BrushStroke>, sw: Int, sh: Int, x: Float, y: Float, w: Float, h: Float, pxPerUnit: Float, base: ViewRaster?,
): ViewRaster {
    val bw = max(1, ceil(w * pxPerUnit).toInt())
    val bh = max(1, ceil(h * pxPerUnit).toInt())
    val reuse = base != null && base.bmp.width == bw && base.bmp.height == bh && base.x == x && base.y == y && base.scale == pxPerUnit
    val bmp = if (reuse) base!!.bmp else ImageBitmap(bw, bh)
    val kx = bw / w
    val ky = bh / h
    ImageScale.with(kx) {
        CanvasDrawScope().draw(Density(1f), LayoutDirection.Ltr, GfxCanvas(bmp), Size(bw.toFloat(), bh.toFloat())) {
            withTransform({ scale(kx, ky, Offset.Zero); translate(-x, -y) }) {
                clipRect(0f, 0f, sw.toFloat(), sh.toFloat()) {
                    if (reuse) drawElement(strokes.last(), null, true) else drawElements(strokes, null, true)
                }
            }
        }
    }
    if (reuse) releaseInk(strokes.last()) else for (st in strokes) releaseInk(st)
    return ViewRaster(strokes, sw, sh, x, y, w, h, pxPerUnit, bmp)
}

/** Imagem da zona visível [vx0,vy0,vx1,vy1] (unidades da folha) ao zoom [zoom]; null se a zona visível não toca a folha. */
private fun viewRasterFor(
    layerId: Long, frameId: Long, strokes: List<BrushStroke>, sw: Int, sh: Int,
    vx0: Float, vy0: Float, vx1: Float, vy1: Float, zoom: Float,
): ViewRaster? {
    viewReady = true
    val cx0 = max(vx0, 0f)
    val cy0 = max(vy0, 0f)
    val cx1 = min(vx1, sw.toFloat())
    val cy1 = min(vy1, sh.toFloat())
    if (cx1 - cx0 < 1f || cy1 - cy0 < 1f || zoom <= 0f) return null
    val key = layerId * 1_000_003L + frameId
    val cur = viewRasterCache[key]
    var viewOk = false
    if (cur != null && cur.sw == sw && cur.sh == sh) {
        val ratio = zoom / cur.scale
        viewOk = ratio in 0.5f..1.25f && cx0 >= cur.x && cy0 >= cur.y && cx1 <= cur.x + cur.w && cy1 <= cur.y + cur.h
        if (viewOk && cur.strokes === strokes) return cur
    }
    val canExtend = viewOk && cur != null && cur.strokes.isNotEmpty() && strokes.size == cur.strokes.size + 1 &&
        strokes[strokes.size - 2] === cur.strokes[cur.strokes.size - 1] && strokes.last().fill == null
    val next = if (canExtend) {
        PerfStats.time("Imagem do zoom (acrescentar traço)") { renderViewRaster(strokes, sw, sh, cur!!.x, cur.y, cur.w, cur.h, cur.scale, cur) }
    } else {
        var b = viewBuilds[key]
        if (b != null && !(b.strokes === strokes && b.sw == sw && b.sh == sh && zoom / b.scale in 0.5f..1.25f &&
                cx0 >= b.x && cy0 >= b.y && cx1 <= b.x + b.w && cy1 <= b.y + b.h)
        ) {
            viewBuilds.remove(key)
            b = null
        }
        if (b == null) {
            val mx = (cx1 - cx0) * 0.25f
            val my = (cy1 - cy0) * 0.25f
            val x0 = max(0f, cx0 - mx)
            val y0 = max(0f, cy0 - my)
            val x1 = min(sw.toFloat(), cx1 + mx)
            val y1 = min(sh.toFloat(), cy1 + my)
            var sc = zoom
            val px = (x1 - x0).toDouble() * sc * (y1 - y0) * sc
            if (px > VIEW_RASTER_MAX_PIXELS) sc *= Math.sqrt(VIEW_RASTER_MAX_PIXELS / px).toFloat()
            if (viewBuilds.size > 8) viewBuilds.clear()
            b = ViewBuild(strokes, sw, sh, x0, y0, x1 - x0, y1 - y0, sc)
            viewBuilds[key] = b
        }
        // Com preenchimentos a ordem de desenho tem duas passagens: faz-se de uma vez (raro).
        val budget = if (strokes.any { it.fill != null }) Long.MAX_VALUE else VIEW_SLICE_NS
        val bb = b
        PerfStats.time("Imagem do zoom (fatia)") { stepViewBuild(bb, budget) }
        if (!b.done) {
            viewReady = false
            StudioRender.requestRedraw()
            return if (cur != null && cur.strokes === strokes && cur.sw == sw && cur.sh == sh) cur else null
        }
        viewBuilds.remove(key)
        ViewRaster(strokes, sw, sh, b.x, b.y, b.w, b.h, b.scale, b.bmp)
    }
    viewRasterCache[key] = next
    var total = 0L
    for (r in viewRasterCache.values) total += r.bmp.width.toLong() * r.bmp.height.toLong() * 4L
    if (total > VIEW_RASTER_MAX_BYTES) {
        val it = viewRasterCache.entries.iterator()
        while (total > VIEW_RASTER_MAX_BYTES && it.hasNext()) {
            val e = it.next()
            if (e.key == key) continue
            total -= e.value.bmp.width.toLong() * e.value.bmp.height.toLong() * 4L
            it.remove()
        }
    }
    return next
}

private fun releaseInk(s: BrushStroke) {
    val c = s.renderCache as? InkRender ?: return
    if (c.myDabs != null) return  // AnimBrush: guarda o seu próprio estado
    s.renderCache = null
    DabRaster.release(c)
}

/**
 * Imagem em cache da camada. Se a lista de traços é a mesma, devolve-a; se só foi acrescentado um traço (sem
 * preenchimento), acrescenta-o à imagem anterior; caso contrário (desfazer, apagar, preenchimento…) redesenha.
 */
private fun rasterFor(layerId: Long, frameId: Long, strokes: List<BrushStroke>, sw: Int, sh: Int, rig: Boolean = false): LayerRaster {
    val key = layerId * 1_000_003L + frameId + (if (rig) 1L shl 60 else 0L)
    val side = if (rig) rigSide(sw, sh) else rasterMaxSide()
    val cur = rasterCache[key]
    if (cur != null && cur.strokes === strokes && cur.sw == sw && cur.sh == sh && cur.bmp.width == rasterWidth(sw, sh, side, rig)) return cur
    val canExtend = cur != null && cur.sw == sw && cur.sh == sh && cur.strokes.isNotEmpty() &&
        strokes.size == cur.strokes.size + 1 && strokes[strokes.size - 2] === cur.strokes[cur.strokes.size - 1] &&
        strokes.last().fill == null
    val next = PerfStats.time(if (rig) "Imagem do rig (criar)" else "Imagem da camada (criar)") { renderRaster(strokes, sw, sh, if (canExtend) cur else null, side, rig) }
    rasterCache[key] = next
    var total = 0L
    for (r in rasterCache.values) total += rasterBytes(r)
    if (total > RASTER_MAX_BYTES) {
        val it = rasterCache.entries.iterator()
        while (total > RASTER_MAX_BYTES && it.hasNext()) {
            val e = it.next()
            if (e.key == key) continue
            total -= rasterBytes(e.value)
            it.remove()
        }
    }
    return next
}

/**
 * Só os traços que tocam a área visível do ecrã (com uma margem pela espessura e pelos carimbos). Usado quando a folha
 * está ampliada e se desenha em vetor: traços fora do ecrã não custam nada. Preenchimentos e imagens ficam sempre.
 */
private fun DrawScope.cullStrokes(strokes: List<BrushStroke>): List<BrushStroke> {
    if (strokes.size < 30) return strokes
    val w = size.width
    val h = size.height
    if (w <= 0f || h <= 0f) return strokes
    val v = StudioRender.view
    val c = listOf(
        v.screenToProject(Point(0f, 0f)), v.screenToProject(Point(w, 0f)),
        v.screenToProject(Point(0f, h)), v.screenToProject(Point(w, h)),
    )
    val minX = c.minOf { it.x }
    val maxX = c.maxOf { it.x }
    val minY = c.minOf { it.y }
    val maxY = c.maxOf { it.y }
    return strokes.filter { s ->
        if (s.fill != null || s.image != null || s.points.isEmpty()) return@filter true
        val b = s.bounds() ?: return@filter true
        val pad = s.width * 2f + 8f
        b.maxX + pad >= minX && b.minX - pad <= maxX && b.maxY + pad >= minY && b.minY - pad <= maxY
    }
}

private fun polyPath(poly: List<Point>): Path {
    val p = Path()
    p.moveTo(poly[0].x, poly[0].y)
    for (i in 1 until poly.size) p.lineTo(poly[i].x, poly[i].y)
    p.close()
    return p
}

private fun polyline(pts: List<Point>): Path {
    val p = Path()
    if (pts.isEmpty()) return p
    p.moveTo(pts[0].x, pts[0].y)
    if (pts.size == 1) p.lineTo(pts[0].x, pts[0].y)
    for (i in 1 until pts.size) p.lineTo(pts[i].x, pts[i].y)
    return p
}

/** Caminho (preencher com a regra não-zero) do contorno do traço, ou null se o motor nativo não está disponível. */
private fun inkPolygons(pts: List<Point>, width: Float, taper: Float, endTaper: Float): Path? {
    val f = try {
        InkOutline.polygons(pts, width, taper, endTaper)
    } catch (e: UnsatisfiedLinkError) {
        return null
    }
    if (f.isEmpty()) return null
    val path = Path()
    var k = 0
    while (k < f.size) {
        val n = f[k].toInt()
        if (n < 3 || k + 1 + 2 * n > f.size) break
        path.moveTo(f[k + 1], f[k + 2])
        for (j in 1 until n) path.lineTo(f[k + 1 + 2 * j], f[k + 2 + 2 * j])
        path.close()
        k += 1 + 2 * n
    }
    return path
}

private fun buildPass(s: BrushStroke, width: Float, alpha: Float): InkPass {
    val pts = s.points
    if (pts.size == 1) return InkPass(width, alpha, null, emptyList(), listOf(Offset(pts[0].x, pts[0].y) to width / 2f))
    // Contorno calculado no C++ (InkOutline): espessura cheia, juntas redondas e, com as pontas afinadas ligadas, pontas que
    // dependem da velocidade do traço (rápido = ponta longa e fina; lento = ponta curta e mais grossa).
    val taper = if (StudioRender.taperEnds) (s.taper / 0.6f).coerceIn(0f, 1.5f) else 0f
    // Em curso, a ponta do fim não se desenha: ficava a mexer-se (e a afinar) debaixo do dedo. Ao levantar a caneta nasce.
    val polys = inkPolygons(pts, width, taper, if (LiveInk.isOn()) 0f else taper)
    if (polys != null) return InkPass(width, alpha, null, listOf(polys), emptyList())
    val shape = StrokeGeometry.buildNatural(pts, width, if (StudioRender.taperEnds) s.taper else 0f)
    var body: Path? = null
    if (shape.body.size >= 2) body = polyline(shape.body)
    val ribbons = ArrayList<Path>()
    val tips = ArrayList<Pair<Offset, Float>>()
    val st = shape.start
    if (st != null) {
        ribbons.add(polyPath(st.polygon))
        tips.add(Offset(st.tip.x, st.tip.y) to st.tipRadius)
    }
    val en = shape.end
    if (en != null) {
        ribbons.add(polyPath(en.polygon))
        tips.add(Offset(en.tip.x, en.tip.y) to en.tipRadius)
    }
    if (body == null && ribbons.isEmpty() && shape.body.isNotEmpty()) {
        tips.add(Offset(shape.body[0].x, shape.body[0].y) to width / 2f)
    }
    return InkPass(width, alpha, body, ribbons, tips)
}

/**
 * Desenha um carimbo no caminho [path]. Nas árvores (CONIFER, ROUNDTREE) a copa vai para [path], o tronco para
 * [trunk] e as rugas do tronco para [bark], para poderem ter cores diferentes.
 */
private fun addStamp(path: Path, shape: StampShape, st: Stamp, trunk: Path? = null, bark: Path? = null) {
    val c = cos(st.rotation)
    val sn = sin(st.rotation)
    fun wx(lx: Float, ly: Float) = st.x + lx * c - ly * sn
    fun wy(lx: Float, ly: Float) = st.y + lx * sn + ly * c
    val r = st.size / 2f
    val twoPi = 2f * PI.toFloat()

    /** Polígono fechado em [target] a partir de pares x,y locais. */
    fun polyOn(target: Path, vararg v: Float) {
        var i = 0
        while (i + 1 < v.size) {
            if (i == 0) target.moveTo(wx(v[0], v[1]), wy(v[0], v[1])) else target.lineTo(wx(v[i], v[i + 1]), wy(v[i], v[i + 1]))
            i += 2
        }
        target.close()
    }

    fun poly(vararg v: Float) = polyOn(path, *v)

    /** Disco em coordenadas locais. */
    fun disc(cx: Float, cy: Float, rad: Float) {
        val x = wx(cx, cy)
        val y = wy(cx, cy)
        path.addOval(Rect(x - rad, y - rad, x + rad, y + rad))
    }

    /** Fita de espessura 2w ao longo de uma polilinha local. */
    fun ribbon(xs: FloatArray, ys: FloatArray, w: Float) {
        for (i in xs.indices) {
            if (i == 0) path.moveTo(wx(xs[i], ys[i] - w), wy(xs[i], ys[i] - w)) else path.lineTo(wx(xs[i], ys[i] - w), wy(xs[i], ys[i] - w))
        }
        for (i in xs.indices.reversed()) path.lineTo(wx(xs[i], ys[i] + w), wy(xs[i], ys[i] + w))
        path.close()
    }

    when (shape) {
        StampShape.GRAIN, StampShape.DOT -> path.addOval(Rect(st.x - r, st.y - r, st.x + r, st.y + r))
        StampShape.STAR -> {
            for (i in 0 until 8) {
                val ang = i * (PI.toFloat() / 4f)
                val rad = if (i % 2 == 0) r else r * 0.3f
                val lx = cos(ang) * rad
                val ly = sin(ang) * rad
                if (i == 0) path.moveTo(wx(lx, ly), wy(lx, ly)) else path.lineTo(wx(lx, ly), wy(lx, ly))
            }
            path.close()
        }
        StampShape.LEAF -> {
            val len = st.size
            val wid = st.size * 0.28f
            path.moveTo(wx(0f, 0f), wy(0f, 0f))
            path.quadraticTo(wx(len * 0.5f, wid), wy(len * 0.5f, wid), wx(len, 0f), wy(len, 0f))
            path.quadraticTo(wx(len * 0.5f, -wid), wy(len * 0.5f, -wid), wx(0f, 0f), wy(0f, 0f))
            path.close()
        }
        StampShape.GRASS -> {
            val hgt = st.size
            val base = max(1f, st.size * 0.07f)
            val bend = hgt * 0.25f
            path.moveTo(wx(0f, -base), wy(0f, -base))
            path.quadraticTo(wx(hgt * 0.55f, -base * 0.4f + bend), wy(hgt * 0.55f, -base * 0.4f + bend), wx(hgt, bend * 1.4f), wy(hgt, bend * 1.4f))
            path.quadraticTo(wx(hgt * 0.55f, base * 0.4f + bend), wy(hgt * 0.55f, base * 0.4f + bend), wx(0f, base), wy(0f, base))
            path.close()
        }
        StampShape.HAIR -> {
            val len = st.size
            val w = max(0.5f, st.size * 0.025f)
            val bend = len * 0.18f
            path.moveTo(wx(0f, -w), wy(0f, -w))
            path.quadraticTo(wx(len * 0.5f, -w * 0.5f + bend), wy(len * 0.5f, -w * 0.5f + bend), wx(len, bend * 1.5f), wy(len, bend * 1.5f))
            path.quadraticTo(wx(len * 0.5f, w * 0.5f + bend), wy(len * 0.5f, w * 0.5f + bend), wx(0f, w), wy(0f, w))
            path.close()
        }
        StampShape.NEEDLE -> {
            val len = st.size
            val w = max(0.5f, st.size * 0.04f)
            path.moveTo(wx(0f, -w), wy(0f, -w))
            path.lineTo(wx(len, 0f), wy(len, 0f))
            path.lineTo(wx(0f, w), wy(0f, w))
            path.close()
        }
        StampShape.PETAL -> {
            val len = st.size
            val wid = st.size * 0.45f
            path.moveTo(wx(0f, 0f), wy(0f, 0f))
            path.cubicTo(wx(len * 0.3f, -wid), wy(len * 0.3f, -wid), wx(len * 0.9f, -wid), wy(len * 0.9f, -wid), wx(len, 0f), wy(len, 0f))
            path.cubicTo(wx(len * 0.9f, wid), wy(len * 0.9f, wid), wx(len * 0.3f, wid), wy(len * 0.3f, wid), wx(0f, 0f), wy(0f, 0f))
            path.close()
        }
        StampShape.FLAKE -> {
            val w = max(0.4f, r * 0.1f)
            for (i in 0 until 6) {
                val ang = i * (PI.toFloat() / 3f)
                val ax = cos(ang) * r
                val ay = sin(ang) * r
                val qx = -sin(ang) * w
                val qy = cos(ang) * w
                path.moveTo(wx(qx, qy), wy(qx, qy))
                path.lineTo(wx(ax, ay), wy(ax, ay))
                path.lineTo(wx(-qx, -qy), wy(-qx, -qy))
                path.close()
            }
        }
        StampShape.STREAK, StampShape.RAIN -> {
            val len = st.size
            val w = max(0.5f, st.size * 0.02f)
            path.moveTo(wx(-len / 2f, -w), wy(-len / 2f, -w))
            path.lineTo(wx(len / 2f, -w * 0.3f), wy(len / 2f, -w * 0.3f))
            path.lineTo(wx(len / 2f, w * 0.3f), wy(len / 2f, w * 0.3f))
            path.lineTo(wx(-len / 2f, w), wy(-len / 2f, w))
            path.close()
        }
        StampShape.DASH -> {
            val len = st.size
            val w = max(0.8f, st.size * 0.15f)
            path.moveTo(wx(-len / 2f, -w), wy(-len / 2f, -w))
            path.lineTo(wx(len / 2f, -w), wy(len / 2f, -w))
            path.lineTo(wx(len / 2f, w), wy(len / 2f, w))
            path.lineTo(wx(-len / 2f, w), wy(-len / 2f, w))
            path.close()
        }
        StampShape.BOLT -> {
            val len = st.size
            val w = max(0.7f, st.size * 0.035f)
            val xs = floatArrayOf(0f, 0.2f, 0.4f, 0.6f, 0.8f, 1f)
            val ys = floatArrayOf(0f, -0.16f, 0.12f, -0.18f, 0.1f, 0f)
            for (i in xs.indices) {
                val lx = xs[i] * len
                val ly = ys[i] * len - w
                if (i == 0) path.moveTo(wx(lx, ly), wy(lx, ly)) else path.lineTo(wx(lx, ly), wy(lx, ly))
            }
            for (i in xs.indices.reversed()) {
                val lx = xs[i] * len
                val ly = ys[i] * len + w
                path.lineTo(wx(lx, ly), wy(lx, ly))
            }
            path.close()
        }
        StampShape.TWIG -> {
            val len = st.size
            val w = max(0.6f, st.size * 0.035f)
            fun spike(bx: Float, by: Float, tx: Float, ty: Float, ww: Float) {
                val dx = tx - bx
                val dy = ty - by
                val l = max(0.001f, hypot(dx, dy))
                val nx = -dy / l * ww
                val ny = dx / l * ww
                path.moveTo(wx(bx + nx, by + ny), wy(bx + nx, by + ny))
                path.lineTo(wx(tx, ty), wy(tx, ty))
                path.lineTo(wx(bx - nx, by - ny), wy(bx - nx, by - ny))
                path.close()
            }
            spike(0f, 0f, len, 0f, w)
            spike(len * 0.35f, 0f, len * 0.7f, -len * 0.32f, w * 0.8f)
            spike(len * 0.55f, 0f, len * 0.88f, len * 0.3f, w * 0.8f)
        }
        // ---- Formas geométricas ----
        StampShape.SQUARE -> poly(-r, -r, r, -r, r, r, -r, r)
        StampShape.TRIANGLE -> poly(0f, -r, r, r * 0.8f, -r, r * 0.8f)
        StampShape.DIAMOND -> poly(0f, -r, r, 0f, 0f, r, -r, 0f)
        StampShape.HEXAGON -> {
            for (i in 0 until 6) {
                val a = i * (PI.toFloat() / 3f)
                val lx = cos(a) * r
                val ly = sin(a) * r
                if (i == 0) path.moveTo(wx(lx, ly), wy(lx, ly)) else path.lineTo(wx(lx, ly), wy(lx, ly))
            }
            path.close()
        }
        StampShape.RING, StampShape.BUBBLE -> {
            val n = 20
            for (i in 0..n) {
                val a = i * twoPi / n
                val lx = cos(a) * r
                val ly = sin(a) * r
                if (i == 0) path.moveTo(wx(lx, ly), wy(lx, ly)) else path.lineTo(wx(lx, ly), wy(lx, ly))
            }
            path.close()
            // Anel interior com sentido contrário: faz o buraco.
            for (i in 0..n) {
                val a = -i * twoPi / n
                val lx = cos(a) * r * 0.62f
                val ly = sin(a) * r * 0.62f
                if (i == 0) path.moveTo(wx(lx, ly), wy(lx, ly)) else path.lineTo(wx(lx, ly), wy(lx, ly))
            }
            path.close()
            if (shape == StampShape.BUBBLE) disc(-r * 0.3f, -r * 0.3f, r * 0.13f)
        }
        StampShape.HEART -> {
            path.moveTo(wx(0f, r * 0.9f), wy(0f, r * 0.9f))
            path.cubicTo(wx(-r * 1.3f, r * 0.1f), wy(-r * 1.3f, r * 0.1f), wx(-r * 0.7f, -r * 0.9f), wy(-r * 0.7f, -r * 0.9f), wx(0f, -r * 0.35f), wy(0f, -r * 0.35f))
            path.cubicTo(wx(r * 0.7f, -r * 0.9f), wy(r * 0.7f, -r * 0.9f), wx(r * 1.3f, r * 0.1f), wy(r * 1.3f, r * 0.1f), wx(0f, r * 0.9f), wy(0f, r * 0.9f))
            path.close()
        }
        StampShape.CROWN -> poly(-r, r * 0.7f, -r, -r * 0.4f, -r * 0.5f, r * 0.1f, 0f, -r * 0.8f, r * 0.5f, r * 0.1f, r, -r * 0.4f, r, r * 0.7f)
        StampShape.SPIRAL -> {
            val n = 48
            val w = max(0.5f, r * 0.08f)
            val sx = FloatArray(n + 1)
            val sy = FloatArray(n + 1)
            for (i in 0..n) {
                val t = i / n.toFloat()
                val a = t * 2.5f * twoPi
                sx[i] = cos(a) * r * t
                sy[i] = sin(a) * r * t
            }
            val nx = FloatArray(n + 1)
            val ny = FloatArray(n + 1)
            for (i in 0..n) {
                val j0 = max(i - 1, 0)
                val j1 = min(i + 1, n)
                val tx = sx[j1] - sx[j0]
                val ty = sy[j1] - sy[j0]
                val l = max(1e-4f, hypot(tx, ty))
                nx[i] = -ty / l * w
                ny[i] = tx / l * w
            }
            for (i in 0..n) {
                val lx = sx[i] + nx[i]
                val ly = sy[i] + ny[i]
                if (i == 0) path.moveTo(wx(lx, ly), wy(lx, ly)) else path.lineTo(wx(lx, ly), wy(lx, ly))
            }
            for (i in n downTo 0) path.lineTo(wx(sx[i] - nx[i], sy[i] - ny[i]), wy(sx[i] - nx[i], sy[i] - ny[i]))
            path.close()
        }
        StampShape.ARROW -> poly(-r, -r * 0.2f, r * 0.3f, -r * 0.2f, r * 0.3f, -r * 0.6f, r, 0f, r * 0.3f, r * 0.6f, r * 0.3f, r * 0.2f, -r, r * 0.2f)
        StampShape.CROSS -> poly(
            -r * 0.3f, -r, r * 0.3f, -r, r * 0.3f, -r * 0.3f, r, -r * 0.3f, r, r * 0.3f, r * 0.3f, r * 0.3f,
            r * 0.3f, r, -r * 0.3f, r, -r * 0.3f, r * 0.3f, -r, r * 0.3f, -r, -r * 0.3f, -r * 0.3f, -r * 0.3f,
        )
        StampShape.DROPLET -> {
            path.moveTo(wx(0f, -r), wy(0f, -r))
            path.cubicTo(wx(r * 0.9f, r * 0.1f), wy(r * 0.9f, r * 0.1f), wx(r * 0.8f, r), wy(r * 0.8f, r), wx(0f, r), wy(0f, r))
            path.cubicTo(wx(-r * 0.8f, r), wy(-r * 0.8f, r), wx(-r * 0.9f, r * 0.1f), wy(-r * 0.9f, r * 0.1f), wx(0f, -r), wy(0f, -r))
            path.close()
        }
        StampShape.SPLAT -> {
            val n = 14
            for (i in 0 until n) {
                val a = i * twoPi / n
                val rad = r * (0.55f + 0.45f * abs(sin(i * 1.7f + st.rotation * 4f)))
                val lx = cos(a) * rad
                val ly = sin(a) * rad
                if (i == 0) path.moveTo(wx(lx, ly), wy(lx, ly)) else path.lineTo(wx(lx, ly), wy(lx, ly))
            }
            path.close()
            disc(cos(3f) * r * 1.05f, sin(3f) * r * 1.05f, r * 0.12f)
            disc(cos(5.2f) * r * 1.1f, sin(5.2f) * r * 1.1f, r * 0.08f)
        }
        StampShape.BRICK -> poly(-r, -r * 0.5f, r, -r * 0.5f, r, r * 0.5f, -r, r * 0.5f)
        StampShape.FLOWER -> {
            for (i in 0 until 5) {
                val a = i * twoPi / 5f
                disc(cos(a) * r * 0.5f, sin(a) * r * 0.5f, r * 0.36f)
            }
            disc(0f, 0f, r * 0.22f)
        }
        StampShape.CONIFER -> {
            poly(0f, -r, r * 0.6f, -r * 0.2f, -r * 0.6f, -r * 0.2f)
            poly(0f, -r * 0.5f, r * 0.8f, r * 0.4f, -r * 0.8f, r * 0.4f)
            poly(0f, r * 0.1f, r, r * 0.9f, -r, r * 0.9f)
            polyOn(trunk ?: path, -r * 0.12f, r * 0.9f, r * 0.12f, r * 0.9f, r * 0.12f, r * 1.1f, -r * 0.12f, r * 1.1f)
            if (bark != null) {
                polyOn(bark, -r * 0.07f, r * 0.9f, -r * 0.04f, r * 0.9f, -r * 0.04f, r * 1.1f, -r * 0.07f, r * 1.1f)
                polyOn(bark, r * 0.04f, r * 0.9f, r * 0.06f, r * 0.9f, r * 0.06f, r * 1.1f, r * 0.04f, r * 1.1f)
            }
        }
        StampShape.ROUNDTREE -> {
            disc(0f, -r * 0.25f, r * 0.65f)
            disc(-r * 0.45f, -r * 0.05f, r * 0.45f)
            disc(r * 0.45f, -r * 0.05f, r * 0.45f)
            polyOn(trunk ?: path, -r * 0.1f, r * 0.3f, r * 0.1f, r * 0.3f, r * 0.1f, r, -r * 0.1f, r)
            if (bark != null) {
                polyOn(bark, -r * 0.06f, r * 0.3f, -r * 0.03f, r * 0.3f, -r * 0.03f, r, -r * 0.06f, r)
                polyOn(bark, r * 0.03f, r * 0.35f, r * 0.055f, r * 0.35f, r * 0.055f, r * 0.95f, r * 0.03f, r * 0.95f)
            }
        }
        StampShape.BAMBOO -> {
            poly(-r * 0.1f, -r, r * 0.1f, -r, r * 0.1f, r, -r * 0.1f, r)
            poly(-r * 0.16f, -r * 0.35f, r * 0.16f, -r * 0.35f, r * 0.16f, -r * 0.28f, -r * 0.16f, -r * 0.28f)
            poly(-r * 0.16f, r * 0.4f, r * 0.16f, r * 0.4f, r * 0.16f, r * 0.47f, -r * 0.16f, r * 0.47f)
            poly(r * 0.1f, -r * 0.3f, r * 0.85f, -r * 0.55f, r * 0.1f, -r * 0.12f)
        }
        StampShape.MOUNTAIN -> poly(-r, r * 0.7f, -r * 0.3f, -r * 0.6f, 0f, -r * 0.1f, r * 0.3f, -r, r, r * 0.7f)
        StampShape.PUFF -> {
            disc(0f, 0f, r * 0.6f)
            disc(-r * 0.5f, r * 0.15f, r * 0.42f)
            disc(r * 0.5f, r * 0.15f, r * 0.42f)
            disc(0f, -r * 0.3f, r * 0.45f)
        }
        StampShape.WAVE -> {
            val n = 16
            val xs = FloatArray(n + 1) { -r + 2f * r * it / n }
            val ys = FloatArray(n + 1) { sin(it / n.toFloat() * twoPi) * r * 0.35f }
            ribbon(xs, ys, max(0.8f, r * 0.1f))
        }
        StampShape.ZIGZAG -> {
            val xs = FloatArray(5) { -r + 2f * r * it / 4f }
            val ys = floatArrayOf(0f, -0.3f * r, 0.3f * r, -0.3f * r, 0f)
            ribbon(xs, ys, max(0.8f, r * 0.08f))
        }
        StampShape.SCRATCH -> {
            val w = max(0.4f, r * 0.05f)
            poly(-r, 0f, -r * 0.2f, -w, r * 0.5f, -w * 0.5f, r, 0f, r * 0.4f, w, -r * 0.3f, w * 0.4f)
        }
        StampShape.BURST -> {
            val w = max(0.4f, r * 0.06f)
            for (i in 0 until 12) {
                val ang = i * (PI.toFloat() / 6f)
                val ax = cos(ang) * r
                val ay = sin(ang) * r
                val qx = -sin(ang) * w
                val qy = cos(ang) * w
                path.moveTo(wx(qx, qy), wy(qx, qy))
                path.lineTo(wx(ax, ay), wy(ax, ay))
                path.lineTo(wx(-qx, -qy), wy(-qx, -qy))
                path.close()
            }
        }
        StampShape.LINE -> {
            val w = max(0.6f, r * 0.05f)
            poly(-r, -w, r, -w, r, w, -r, w)
        }
        StampShape.CACTUS -> {
            poly(-r * 0.18f, -r, r * 0.18f, -r, r * 0.18f, r, -r * 0.18f, r)
            poly(-r * 0.18f, r * 0.1f, -r * 0.7f, r * 0.1f, -r * 0.7f, -r * 0.5f, -r * 0.5f, -r * 0.5f, -r * 0.5f, -r * 0.1f, -r * 0.18f, -r * 0.1f)
            poly(r * 0.18f, r * 0.2f, r * 0.7f, r * 0.2f, r * 0.7f, -r * 0.4f, r * 0.5f, -r * 0.4f, r * 0.5f, 0f, r * 0.18f, 0f)
        }
        StampShape.ROCK -> {
            val n = 9
            for (i in 0 until n) {
                val a = i * twoPi / n
                val rad = r * (0.7f + 0.3f * sin(i * 2.3f + st.rotation * 5f))
                val lx = cos(a) * rad
                val ly = sin(a) * rad * 0.8f
                if (i == 0) path.moveTo(wx(lx, ly), wy(lx, ly)) else path.lineTo(wx(lx, ly), wy(lx, ly))
            }
            path.close()
        }
        StampShape.FERN -> {
            poly(-r * 0.04f, -r, r * 0.04f, -r, r * 0.04f, r, -r * 0.04f, r)
            for (k in 0..5) {
                val y = r * 0.8f - k * r * 0.32f
                val len = r * (0.7f - k * 0.09f)
                poly(0f, y, len, y - r * 0.2f, 0f, y - r * 0.08f)
                poly(0f, y, -len, y - r * 0.2f, 0f, y - r * 0.08f)
            }
        }
        StampShape.STAR5 -> {
            for (i in 0 until 10) {
                val a = -PI.toFloat() / 2f + i * (PI.toFloat() / 5f)
                val rad = if (i % 2 == 0) r else r * 0.42f
                val lx = cos(a) * rad
                val ly = sin(a) * rad
                if (i == 0) path.moveTo(wx(lx, ly), wy(lx, ly)) else path.lineTo(wx(lx, ly), wy(lx, ly))
            }
            path.close()
        }
        StampShape.FLAME -> {
            path.moveTo(wx(r * 0.1f, -r), wy(r * 0.1f, -r))
            path.cubicTo(wx(r * 1.0f, -r * 0.1f), wy(r * 1.0f, -r * 0.1f), wx(r * 0.6f, r), wy(r * 0.6f, r), wx(0f, r), wy(0f, r))
            path.cubicTo(wx(-r * 0.7f, r), wy(-r * 0.7f, r), wx(-r * 0.8f, -r * 0.1f), wy(-r * 0.8f, -r * 0.1f), wx(-r * 0.1f, -r * 0.4f), wy(-r * 0.1f, -r * 0.4f))
            path.cubicTo(wx(0f, -r * 0.5f), wy(0f, -r * 0.5f), wx(r * 0.1f, -r * 0.7f), wy(r * 0.1f, -r * 0.7f), wx(r * 0.1f, -r), wy(r * 0.1f, -r))
            path.close()
        }
        StampShape.NONE -> {}
    }
}

private fun seedOf(s: BrushStroke): Long {
    val first = s.points.firstOrNull() ?: return 0L
    return ((first.x * 131f).toInt() * 31 + (first.y * 131f).toInt()).toLong()
}

private fun buildStamps(s: BrushStroke, preset: BrushPreset): List<Pair<Float, Path>> {
    val low = Path()
    val mid = Path()
    val high = Path()
    for (st in StampGeometry.generate(s.points, s.width, preset, seedOf(s).toInt())) {
        val target = if (st.alpha < 0.5f) low else if (st.alpha < 0.8f) mid else high
        addStamp(target, preset.stamp, st)
    }
    return listOf(0.4f to low, 0.7f to mid, 1f to high)
}

/** Carimbos da natureza com cores próprias (motor mantido para projetos antigos). */
private fun buildNatureStamps(s: BrushStroke, preset: BrushPreset, nature: Nature): List<TintBucket> {
    val crown = arrayOf(Path(), Path(), Path())
    val trunkA = Path()
    val trunkB = Path()
    val bark = Path()
    val stamps = StampGeometry.generate(s.points, s.width, preset, seedOf(s).toInt())
    for ((k, st) in stamps.withIndex()) {
        val pick = (k * 7 + (abs(st.x) * 3f).toInt() + (abs(st.y) * 5f).toInt()) % 3
        when (nature) {
            Nature.TREE -> addStamp(crown[pick], preset.stamp, st, if (k % 2 == 0) trunkA else trunkB, bark)
            Nature.BRANCH -> addStamp(if (k % 2 == 0) trunkA else trunkB, preset.stamp, st)
            else -> addStamp(crown[pick], preset.stamp, st)
        }
    }
    val out = ArrayList<TintBucket>()
    if (nature == Nature.TREE || nature == Nature.BRANCH) {
        out.add(TintBucket(trunkA, 1f, 0f, BrownA))
        out.add(TintBucket(trunkB, 1f, 0f, BrownB))
    }
    if (nature == Nature.TREE) out.add(TintBucket(bark, 1f, 0f, BarkDark))
    if (nature != Nature.BRANCH) {
        out.add(TintBucket(crown[0], 1f, -0.28f, null))
        out.add(TintBucket(crown[1], 1f, 0f, null))
        out.add(TintBucket(crown[2], 1f, 0.22f, null))
    }
    return out
}

private fun buildInk(s: BrushStroke): InkRender {
    // Pincel importado de um PNG: linha contínua e uniforme; a textura do PNG decide onde fica tinta.
    val custom = CustomBrushes.find(s.brush)
    if (custom != null) {
        val texture = CustomBrushes.tip(custom.id)
        if (texture != null) {
            return InkRender(
                listOf(buildPass(s, s.width, 1f)), null, null, 0f, 0f, null, 0f, GrainKind.PAPER,
                strip = buildTexStrip(s.points, s.width, texture),
            )
        }
    }
    // Pincel do libmypaint: os toques vêm do motor nativo.
    val mp = MyPaintBrushes.find(s.brush)
    if (mp != null) {
        val dabs = MyPaintBrushes.dabs(mp, s)
        if (dabs != null) {
            return InkRender(emptyList(), null, null, 0f, 0f, null, 0f, GrainKind.PAPER, myDabs = dabs)
        }
    }
    val preset = if (s.brush.isNotEmpty()) BrushLibrary.byIdOrNull(s.brush) else null
    val grain = preset?.grain ?: 0f
    val gk = preset?.texture ?: GrainKind.PAPER
    if (preset != null && preset.stamp != StampShape.NONE) {
        val nature = BrushDynamics.nature(preset)
        if (nature != Nature.NONE) {
            return InkRender(emptyList(), null, null, 0f, 0f, null, grain, gk, tinted = buildNatureStamps(s, preset, nature))
        }
        return InkRender(emptyList(), buildStamps(s, preset), null, 0f, 0f, null, grain, gk)
    }
    if (preset != null) {
        // Pincéis de cerdas (óleo, acrílico, guache, leque…): toques com cerdas rodados pela direção do traço.
        val br = BrushDynamics.bristle(preset)
        if (br > 0f) {
            val variant = (((seedOf(s) % 6L) + 6L) % 6L).toInt()
            return InkRender(emptyList(), null, StampGeometry.dabs(s.points, s.width, 0f, 0.06f), 0.5f, 0.7f, null, grain, gk, br, variant)
        }
        // Lápis realista: grafite que se acumula toque a toque, borda esfumada (dureza), ponta irregular e pontas
        // que começam e acabam esbatidas, sem afinar a espessura. O grão do papel corta o grafite nos vales.
        val pen = BrushDynamics.pencil(preset)
        if (pen != null) {
            val dabs = StampGeometry.penDabs(s.points, s.width, pen.spacing, pen.fade, 0.25f, pen.jitter, seedOf(s).toInt())
            return InkRender(emptyList(), null, dabs, pen.hardness, pen.flow, null, grain, gk)
        }
    }
    if (preset != null && preset.soft) {
        val spacing = 0.08f
        val flow = 1f - Math.pow(0.05, spacing.toDouble()).toFloat()
        val dabTaper = if (StudioRender.taperEnds) s.taper * 0.4f else 0f
        return InkRender(emptyList(), null, StampGeometry.dabs(s.points, s.width, dabTaper, spacing), s.hardness.coerceIn(0f, 1f), flow, null, grain, gk)
    }
    if (preset != null && preset.lines > 1) {
        val pl = StrokeGeometry.parallel(s.points, s.width, preset.lines)
        val rnd = java.util.Random(seedOf(s))
        val lines = pl.lines.map { pts -> LineRender(polyline(pts), pl.lineWidth, 1f - preset.lineJitter * rnd.nextFloat()) }
        return InkRender(emptyList(), null, null, 0f, 0f, lines, grain, gk)
    }
    // A borracha de traço contínuo é ligeiramente mais larga (sangra ERASER_BLEED) para não deixar fio de cor.
    val w = if (s.erase) s.width + ERASER_BLEED else s.width
    val h = s.hardness.coerceIn(0f, 1f)
    if (h > 0.95f) return InkRender(listOf(buildPass(s, w, 1f)), null, null, 0f, 0f, null, grain, gk)
    // Traços antigos com borda suave: passagens empilhadas.
    val core = w * (0.4f + 0.6f * h)
    val span = w - core
    return InkRender(
        listOf(
            buildPass(s, w, 0.14f),
            buildPass(s, core + span * 0.66f, 0.2f),
            buildPass(s, core + span * 0.33f, 0.3f),
            buildPass(s, core, 1f),
        ),
        null, null, 0f, 0f, null, grain, gk,
    )
}

private fun dabImage(hardness: Float): ImageBitmap {
    val key = (hardness.coerceIn(0f, 1f) * 20f).roundToInt()
    return dabCache.getOrPut(key) {
        val h = key / 20f
        val n = 64
        val c = (n - 1) / 2f
        val px = IntArray(n * n)
        for (y in 0 until n) {
            for (x in 0 until n) {
                val d = hypot(x - c, y - c) / (n / 2f)
                val a = if (d >= 1f) 0f else if (d <= h) 1f else {
                    val t = (1f - d) / (1f - h)
                    t * t * (3f - 2f * t)
                }
                px[y * n + x] = ((a * 255f).roundToInt() shl 24) or 0xFFFFFF
            }
        }
        val bmp = Bitmap.createBitmap(n, n, Bitmap.Config.ARGB_8888)
        bmp.setPixels(px, 0, n, 0, 0, n, n)
        bmp.asImageBitmap()
    }
}

/**
 * Toque de pincel de cerdas: cada linha do bitmap é um fio de cerda com intensidade própria (eixo x = direção do
 * traço). Com os toques muito juntos, as cerdas ficam contínuas ao longo do traço, como num pincel de óleo real.
 * [amount] é o contraste entre cerdas (0 = sem cerdas); [variant] muda a disposição de um traço para outro.
 */
private fun bristleImage(variant: Int, amount: Float): ImageBitmap {
    val key = variant * 100 + (amount.coerceIn(0f, 1f) * 20f).roundToInt()
    return bristleCache.getOrPut(key) {
        val n = 64
        val rnd = java.util.Random(1000L + variant)
        val raw = FloatArray(n) { rnd.nextFloat() }
        val sm = FloatArray(n) { i -> raw[i] * 0.6f + raw[(i + 1) % n] * 0.2f + raw[(i + n - 1) % n] * 0.2f }
        var lo = Float.MAX_VALUE
        var hi = -Float.MAX_VALUE
        for (v in sm) { if (v < lo) lo = v; if (v > hi) hi = v }
        val span = max(1e-4f, hi - lo)
        val a0 = amount.coerceIn(0f, 1f)
        val c = (n - 1) / 2f
        val px = IntArray(n * n)
        for (y in 0 until n) {
            // Intensidade deste fio: entre (1 - amount) e 1.
            val strand = 1f - a0 * (1f - (0.15f + 0.85f * (sm[y] - lo) / span))
            for (x in 0 until n) {
                val d = hypot(x - c, y - c) / (n / 2f)
                val mask = if (d >= 1f) 0f else {
                    val t = ((1f - d) / 0.3f).coerceIn(0f, 1f)
                    t * t * (3f - 2f * t)
                }
                px[y * n + x] = ((mask * strand * 255f).roundToInt().coerceIn(0, 255) shl 24) or 0xFFFFFF
            }
        }
        val bmp = Bitmap.createBitmap(n, n, Bitmap.Config.ARGB_8888)
        bmp.setPixels(px, 0, n, 0, 0, n, n)
        bmp.asImageBitmap()
    }
}

// ---------------------------------------------------------------------------------------------
// Texturas procedurais (256×256, repetem sem costuras). Tudo gerado por código.
// ---------------------------------------------------------------------------------------------

/** Ruído de valor com [cx]×[cy] células por azulejo, interpolado com suavização; repete sem costuras. */
private fun valueNoise(n: Int, cx: Int, cy: Int, rnd: java.util.Random): FloatArray {
    val grid = FloatArray(cx * cy) { rnd.nextFloat() }
    val out = FloatArray(n * n)
    val sx = n.toFloat() / cx
    val sy = n.toFloat() / cy
    for (y in 0 until n) {
        val fy = y / sy
        val y0 = fy.toInt() % cy
        val y1 = (y0 + 1) % cy
        val t0 = fy - fy.toInt()
        val ty = t0 * t0 * (3f - 2f * t0)
        for (x in 0 until n) {
            val fx = x / sx
            val x0 = fx.toInt() % cx
            val x1 = (x0 + 1) % cx
            val u0 = fx - fx.toInt()
            val tx = u0 * u0 * (3f - 2f * u0)
            val a = grid[y0 * cx + x0] + (grid[y0 * cx + x1] - grid[y0 * cx + x0]) * tx
            val b = grid[y1 * cx + x0] + (grid[y1 * cx + x1] - grid[y1 * cx + x0]) * tx
            out[y * n + x] = a + (b - a) * ty
        }
    }
    return out
}

private fun normalized(a: FloatArray): FloatArray {
    var lo = Float.MAX_VALUE
    var hi = -Float.MAX_VALUE
    for (v in a) { if (v < lo) lo = v; if (v > hi) hi = v }
    val span = max(1e-4f, hi - lo)
    return FloatArray(a.size) { (a[it] - lo) / span }
}

private fun blendNoise(n: Int, parts: List<Pair<FloatArray, Float>>): FloatArray {
    val out = FloatArray(n * n)
    for ((arr, w) in parts) for (i in out.indices) out[i] += arr[i] * w
    return normalized(out)
}

/** Ruído celular (Worley): distância ao ponto mais próximo (f1) e ao segundo (f2), repete sem costuras. */
private fun worley(n: Int, cells: Int, rnd: java.util.Random): Pair<FloatArray, FloatArray> {
    val ptx = FloatArray(cells * cells) { rnd.nextFloat() }
    val pty = FloatArray(cells * cells) { rnd.nextFloat() }
    val f1 = FloatArray(n * n)
    val f2 = FloatArray(n * n)
    val k = cells.toFloat() / n
    for (y in 0 until n) {
        val v = y * k
        val cy0 = floor(v).toInt()
        for (x in 0 until n) {
            val u = x * k
            val cx0 = floor(u).toInt()
            var m1 = 9f
            var m2 = 9f
            for (dy in -1..1) {
                for (dx in -1..1) {
                    val ncx = cx0 + dx
                    val ncy = cy0 + dy
                    val idx = (((ncy % cells) + cells) % cells) * cells + (((ncx % cells) + cells) % cells)
                    val ddx = ncx + ptx[idx] - u
                    val ddy = ncy + pty[idx] - v
                    val d = hypot(ddx, ddy)
                    if (d < m1) { m2 = m1; m1 = d } else if (d < m2) m2 = d
                }
            }
            f1[y * n + x] = (m1 / 1.1f).coerceIn(0f, 1f)
            f2[y * n + x] = (m2 / 1.4f).coerceIn(0f, 1f)
        }
    }
    return f1 to f2
}

private fun generateTexture(kind: GrainKind, n: Int): FloatArray {
    val rnd = java.util.Random(7L + kind.ordinal)
    val twoPi = 2f * PI.toFloat()
    return when (kind) {
        GrainKind.PAPER -> blendNoise(
            n, listOf(valueNoise(n, 16, 16, rnd) to 0.18f, valueNoise(n, 32, 32, rnd) to 0.30f, valueNoise(n, 64, 64, rnd) to 0.32f, valueNoise(n, 128, 128, rnd) to 0.20f),
        )
        GrainKind.CANVAS -> {
            val weave = FloatArray(n * n) { i ->
                val x = i % n
                val y = i / n
                (sin(twoPi * x / 8f) * 0.5f + 0.5f) * (sin(twoPi * y / 8f) * 0.5f + 0.5f)
            }
            blendNoise(n, listOf(weave to 0.65f, valueNoise(n, 64, 64, rnd) to 0.35f))
        }
        GrainKind.WOOD -> blendNoise(n, listOf(valueNoise(n, 3, 96, rnd) to 0.6f, valueNoise(n, 6, 160, rnd) to 0.4f))
        GrainKind.STONE -> {
            val f1 = worley(n, 10, rnd).first
            val inv = FloatArray(n * n) { 1f - f1[it] }
            blendNoise(n, listOf(inv to 0.5f, valueNoise(n, 16, 16, rnd) to 0.25f, valueNoise(n, 48, 48, rnd) to 0.25f))
        }
        GrainKind.CLOUD -> blendNoise(
            n, listOf(valueNoise(n, 4, 4, rnd) to 0.45f, valueNoise(n, 8, 8, rnd) to 0.30f, valueNoise(n, 16, 16, rnd) to 0.15f, valueNoise(n, 32, 32, rnd) to 0.10f),
        )
        GrainKind.LEATHER -> {
            val (f1, f2) = worley(n, 24, rnd)
            val edge = FloatArray(n * n) { f2[it] - f1[it] }
            blendNoise(n, listOf(edge to 0.8f, valueNoise(n, 64, 64, rnd) to 0.2f))
        }
        GrainKind.SAND -> {
            val white = FloatArray(n * n) { rnd.nextFloat() }
            blendNoise(n, listOf(valueNoise(n, 128, 128, rnd) to 0.5f, white to 0.5f))
        }
        GrainKind.GRUNGE -> {
            val base = blendNoise(
                n, listOf(valueNoise(n, 6, 6, rnd) to 0.3f, valueNoise(n, 12, 12, rnd) to 0.25f, valueNoise(n, 24, 24, rnd) to 0.2f, valueNoise(n, 48, 48, rnd) to 0.15f, valueNoise(n, 96, 96, rnd) to 0.1f),
            )
            FloatArray(n * n) { i ->
                val t = ((base[i] - 0.35f) / 0.3f).coerceIn(0f, 1f)
                t * t * (3f - 2f * t)
            }
        }
        GrainKind.METAL -> blendNoise(n, listOf(valueNoise(n, 2, 160, rnd) to 0.7f, valueNoise(n, 4, 200, rnd) to 0.3f))
        GrainKind.CONCRETE -> {
            val base = blendNoise(
                n, listOf(valueNoise(n, 8, 8, rnd) to 0.3f, valueNoise(n, 16, 16, rnd) to 0.3f, valueNoise(n, 32, 32, rnd) to 0.25f, valueNoise(n, 64, 64, rnd) to 0.15f),
            )
            repeat(500) { base[rnd.nextInt(base.size)] = 1f }
            base
        }
    }
}

private fun textureData(kind: GrainKind): FloatArray = textureCache.getOrPut(kind) { generateTexture(kind, 256) }

private fun grainImage(kind: GrainKind, strength: Float): ImageBitmap {
    val key = (strength.coerceIn(0f, 1f) * 20f).roundToInt()
    return grainCache.getOrPut(kind.ordinal * 100 + key) {
        val s = key / 20f
        val n = 256
        val noise = textureData(kind)
        val px = IntArray(n * n)
        for (i in px.indices) {
            // Quanto maior o grão, mais os "vales" da textura deixam de receber tinta.
            val a = (255f * (1f - s * noise[i])).roundToInt().coerceIn(0, 255)
            px[i] = (a shl 24) or 0xFFFFFF
        }
        val bmp = Bitmap.createBitmap(n, n, Bitmap.Config.ARGB_8888)
        bmp.setPixels(px, 0, n, 0, 0, n, n)
        bmp.asImageBitmap()
    }
}

// Desenho com anti-aliasing (normal) ou sem ele (modo pixelado escolhido pelo utilizador).

private fun pixelPaint(c: Color, blend: BlendMode): Paint {
    val p = Paint()
    p.isAntiAlias = false
    p.color = c
    p.blendMode = blend
    return p
}

private fun DrawScope.strokePath(path: Path, c: Color, width: Float, blend: BlendMode) {
    if (!StudioRender.pixelated) {
        drawPath(path, c, style = Stroke(width = width, cap = StrokeCap.Round, join = StrokeJoin.Round), blendMode = blend)
        return
    }
    val p = pixelPaint(c, blend)
    p.style = PaintingStyle.Stroke
    p.strokeWidth = width
    p.strokeCap = StrokeCap.Round
    p.strokeJoin = StrokeJoin.Round
    drawContext.canvas.drawPath(path, p)
}

private fun DrawScope.fillPath(path: Path, c: Color, blend: BlendMode) {
    if (!StudioRender.pixelated) {
        drawPath(path, c, blendMode = blend)
        return
    }
    drawContext.canvas.drawPath(path, pixelPaint(c, blend))
}

private fun DrawScope.dot(c: Color, radius: Float, center: Offset, blend: BlendMode) {
    if (!StudioRender.pixelated) {
        drawCircle(c, radius, center, blendMode = blend)
        return
    }
    drawContext.canvas.drawCircle(center, radius, pixelPaint(c, blend))
}

private fun DrawScope.drawPass(p: InkPass, rgb: Color, blend: BlendMode) {
    val c = rgb.copy(alpha = p.alpha)
    val body = p.body
    if (body != null) strokePath(body, c, p.width, blend)
    for (poly in p.polys) fillPath(poly, c, blend)
    for (t in p.tips) dot(c, t.second, t.first, blend)
}

/** Toques redondos; cada um tem a sua opacidade ([Stamp.alpha], usada pelo esbatido nas pontas do lápis). */
private fun DrawScope.drawDabs(dabs: List<Stamp>, hardness: Float, flow: Float, rgb: Color, blend: BlendMode) {
    val img = dabImage(hardness)
    val filter = ColorFilter.tint(rgb, BlendMode.SrcIn)
    for (d in dabs) {
        val k = d.size / 64f
        withTransform({ translate(d.x - d.size / 2f, d.y - d.size / 2f); scale(k, k, Offset.Zero) }) {
            drawImage(img, alpha = flow * d.alpha, colorFilter = filter, blendMode = blend)
        }
    }
}

/** Toques de cerdas: o padrão de cerdas roda com a direção do traço em cada toque. */
private fun DrawScope.drawBristleDabs(dabs: List<Stamp>, variant: Int, amount: Float, flow: Float, rgb: Color, blend: BlendMode) {
    val img = bristleImage(variant, amount)
    val filter = ColorFilter.tint(rgb, BlendMode.SrcIn)
    for (d in dabs) {
        val k = d.size / 64f
        val deg = d.rotation * 180f / PI.toFloat()
        withTransform({
            translate(d.x, d.y)
            rotate(deg, Offset.Zero)
            translate(-d.size / 2f, -d.size / 2f)
            scale(k, k, Offset.Zero)
        }) {
            drawImage(img, alpha = flow, colorFilter = filter, blendMode = blend)
        }
    }
}

/** Desenha os toques [dabs] de um pincel de toques (cerdas ou redondos/lápis) com a cor [rgb]. */
private fun DrawScope.drawDabSet(r: InkRender, dabs: List<Stamp>, rgb: Color, blend: BlendMode) {
    if (r.bristle > 0f) drawBristleDabs(dabs, r.bristleVariant, r.bristle, r.dabFlow, rgb, blend)
    else drawDabs(dabs, r.dabHardness, r.dabFlow, rgb, blend)
}

/**
 * Toques desenhados no C++ numa só imagem (ver [DabRaster]): custo limitado, por isso pincéis grandes ou com textura não
 * travam. Devolve falso se o motor nativo não está disponível (então desenha-se toque a toque, como antes).
 */
private fun DrawScope.drawDabsNative(r: InkRender, dabs: List<Stamp>, rgb: Color, blend: BlendMode): Boolean {
    if (dabs.isEmpty()) return true
    val live = LiveInk.isOn()
    val tex = if (r.grain > 0f) textureData(r.grainKind) else null
    val img = DabRaster.render(
        if (live) null else r, dabs, if (r.bristle > 0f) 1 else 0, r.dabHardness, r.dabFlow, r.bristle, r.bristleVariant, r.grain, tex, live,
    ) ?: return false
    r.grainBaked = true
    val filter = ColorFilter.tint(rgb, BlendMode.SrcIn)
    val size = IntSize(img.w, img.h)
    withTransform({ translate(img.x0, img.y0); scale(1f / img.res, 1f / img.res, Offset.Zero) }) {
        drawImage(
            img.bmp, srcOffset = IntOffset.Zero, srcSize = size, dstOffset = IntOffset.Zero, dstSize = size,
            colorFilter = filter, blendMode = blend, filterQuality = FilterQuality.Medium,
        )
    }
    return true
}

/** Tom da cor: negativo escurece (mistura com preto), positivo clareia (mistura com branco). */
private fun shaded(c: Color, f: Float): Color = if (f < 0f) lerp(c, Color.Black, -f) else lerp(c, Color.White, f * 0.8f)

/** [mono] = tudo na mesma cor (onion skin, borracha): os carimbos da natureza perdem as cores próprias. */
private fun DrawScope.drawRender(r: InkRender, rgb: Color, blend: BlendMode, mono: Boolean) {
    r.myDabs?.let { drawMyPaintDabs(it, rgb, mono, blend); return }
    val strip = r.strip
    if (strip != null && !mono && drawTexStrip(strip, rgb)) return
    val dabs = r.dabs
    val lines = r.lines
    val buckets = r.stampBuckets
    val tinted = r.tinted
    if (tinted != null) {
        for (b in tinted) {
            val col = if (mono) rgb else (b.fixed ?: shaded(rgb, b.shade))
            fillPath(b.path, col.copy(alpha = b.alpha), blend)
        }
    } else if (dabs != null) {
        if (!drawDabsNative(r, dabs, rgb, blend)) drawDabSet(r, dabs, rgb, blend)
    } else if (lines != null) {
        for (l in lines) strokePath(l.path, rgb.copy(alpha = l.alpha), l.width, blend)
    } else if (buckets != null) {
        for (b in buckets) fillPath(b.second, rgb.copy(alpha = b.first), blend)
    } else {
        for (p in r.passes) drawPass(p, rgb, blend)
    }
}

/** Textura do material: mantém o traço só onde a textura (fixa na folha) tem opacidade. */
private fun DrawScope.drawGrain(strength: Float, kind: GrainKind, r: Rect) {
    val shader = ImageShader(grainImage(kind, strength), TileMode.Repeated, TileMode.Repeated)
    drawRect(ShaderBrush(shader), r.topLeft, r.size, blendMode = BlendMode.DstIn)
}

/**
 * Desenha um traço. A opacidade vem do alfa da cor (a da borracha também: a borracha pode apagar só em parte);
 * a borracha usa DstOut (apaga a opacidade, não pinta de branco).
 * Com opacidade < 100%, modo "dentro"/"por trás", toques suaves, cerdas, lápis, textura de PNG ou textura, as
 * peças são desenhadas numa camada que depois recebe o alfa, o modo e a textura, para não escurecer onde as peças se
 * sobrepõem.
 */
internal fun DrawScope.drawInk(s: BrushStroke, tint: Color?, useCache: Boolean) {
    if (s.points.isEmpty()) return
    val cached = s.renderCache as? InkRender
    val render = cached ?: buildInk(s).also { if (useCache) s.renderCache = it }
    val source = tint ?: Color(s.colorArgb)
    val alpha = source.alpha
    val rgb = if (s.erase) Color.Black else source.copy(alpha = 1f)
    val mono = tint != null || s.erase
    val layerBlend = when {
        s.erase -> BlendMode.DstOut
        s.mode == 1 -> BlendMode.SrcAtop
        s.mode == 2 -> BlendMode.DstOver
        else -> BlendMode.SrcOver
    }
    val needLayer = alpha < 0.999f || (!s.erase && s.mode != 0) || render.dabs != null || render.grain > 0f || render.myDabs != null
    if (!needLayer) {
        // Borracha total: duas passagens DstOut tiram o fio de anti-aliasing que sobrava nas bordas ((1-c)² em vez de (1-c)).
        val passes = if (s.erase) 2 else 1
        repeat(passes) { drawRender(render, rgb, if (s.erase) BlendMode.DstOut else BlendMode.SrcOver, mono) }
        return
    }
    val b = s.bounds() ?: return
    val pad = s.width + 2f
    var rect = Rect(b.minX - pad, b.minY - pad, b.maxX + pad, b.maxY + pad)
    // Os pincéis da AnimBrush pintam muito fora do caminho (copas, ramos, brilho): a camada tem de cobrir a imagem toda,
    // senão o traço sai cortado.
    val abRect = render.myDabs?.let { MyPaintBrushes.inkRect(it) }
    if (abRect != null) {
        rect = Rect(min(rect.left, abRect.left), min(rect.top, abRect.top), max(rect.right, abRect.right), max(rect.bottom, abRect.bottom))
    }
    val paint = Paint()
    paint.alpha = alpha
    paint.blendMode = layerBlend
    drawContext.canvas.saveLayer(rect, paint)
    drawRender(render, rgb, BlendMode.SrcOver, mono)
    if (render.grain > 0f && !render.grainBaked) drawGrain(render.grain, render.grainKind, rect)
    drawContext.canvas.restore()
}

// ---------------------------------------------------------------------------------------------
// Traço em curso: toques verdadeiros, sem travar
// ---------------------------------------------------------------------------------------------

private data class LiveSig(
    val layerId: Long, val brush: String, val color: Int, val width: Float, val mode: Int, val erase: Boolean,
    val x0: Float, val y0: Float, val w: Int, val h: Int,
)

/** Imagem (resolução da cache de camadas) onde se acumulam os toques já assentes do traço em curso. */
private var liveBmp: ImageBitmap? = null
private var liveSig: LiveSig? = null
private var liveStamped = 0

/**
 * Traço em curso (o dedo ainda está no ecrã). Os pincéis de toques (lápis, cerdas, suaves) precisam de milhares
 * de toques por traço; redesenhá-los todos a cada movimento do dedo travava. Aqui desenham-se sempre os toques
 * VERDADEIROS (textura, esbatido, dureza), mas de forma incremental: os toques já estáveis (todos menos os da
 * ponta, que ainda mudam com a suavização) são carimbados uma só vez numa imagem do traço, e em cada imagem do
 * ecrã só se junta essa imagem mais os poucos toques novos da ponta. O resultado é o mesmo de quando o dedo
 * levanta. Com zoom (desenho vetorial) o traço tem poucos toques e desenha-se direto.
 */
/** Desenha o traço em curso: igual ao acabado, mas sem a ponta do fim (nasce ao levantar a caneta). */
private fun DrawScope.drawLiveElement(s: BrushStroke, tint: Color?) {
    LiveInk.on.set(true)
    try {
        drawElement(s, tint, false)
    } finally {
        LiveInk.on.set(false)
    }
}

private fun DrawScope.drawLiveStroke(s: BrushStroke, tint: Color?, incremental: Boolean, sw: Int, sh: Int, layerId: Long) {
    // Pincel da AnimBrush: o motor C++ pinta o traço ao vivo, amostra a amostra (ver AnimBrushLive); aqui só se mostra
    // o resultado dele, nunca uma linha provisória.
    if (AnimBrushLive.isActive && AnimBrushes.find(s.brush) != null) {
        drawAnimBrushLive(s, tint, sw, sh)
        return
    }
    val preset = if (s.brush.isNotEmpty()) BrushLibrary.byIdOrNull(s.brush) else null
    val dabBrush = preset != null && CustomBrushes.find(s.brush) == null && (
        BrushDynamics.pencil(preset) != null || BrushDynamics.bristle(preset) > 0f ||
            (preset.soft && preset.stamp == StampShape.NONE)
        )
    if (!incremental || !dabBrush || s.points.size < 2 || s.image != null || s.fill != null) {
        drawLiveElement(s, tint)
        return
    }
    // Toques no C++ (ver DabRaster): uma imagem por imagem do ecrã, com custo limitado, em vez de milhares de toques no ecrã.
    if (dabBrush && DabRaster.available && s.points.size >= 2 && s.image == null && s.fill == null) {
        drawLiveElement(s, tint)
        return
    }
    val render = buildInk(s)
    val dabs = render.dabs
    if (dabs == null || dabs.size < 80) {
        drawLiveElement(s, tint)
        return
    }
    val source = tint ?: Color(s.colorArgb)
    val rgb = if (s.erase) Color.Black else source.copy(alpha = 1f)
    val k = min(1f, RASTER_MAX_SIDE.toFloat() / max(sw, sh))
    val rw = max(1, (sw * k).roundToInt())
    val rh = max(1, (sh * k).roundToInt())
    val sig = LiveSig(layerId, s.brush, s.colorArgb, s.width, s.mode, s.erase, s.points[0].x, s.points[0].y, rw, rh)

    var bmp = liveBmp
    if (bmp == null || bmp.width != rw || bmp.height != rh) {
        bmp = ImageBitmap(rw, rh)
        liveBmp = bmp
        liveSig = null
    }
    if (sig != liveSig || dabs.size < liveStamped) {
        // Traço novo: limpa a imagem do traço.
        CanvasDrawScope().draw(Density(1f), LayoutDirection.Ltr, GfxCanvas(bmp), Size(rw.toFloat(), rh.toFloat())) {
            drawRect(Color.Transparent, blendMode = BlendMode.Clear)
        }
        liveSig = sig
        liveStamped = 0
    }

    // Os toques da ponta ainda mudam com a suavização: ficam de fora da imagem e redesenham-se em cada imagem do ecrã.
    val spacing = max(0.3f, hypot(dabs.last().x - dabs.first().x, dabs.last().y - dabs.first().y) / (dabs.size - 1))
    val tail = ceil((6f * s.width + 40f) / spacing).toInt().coerceIn(8, 600)
    val stable = max(0, dabs.size - tail)
    if (stable > liveStamped) {
        val fresh = dabs.subList(liveStamped, stable)
        CanvasDrawScope().draw(Density(1f), LayoutDirection.Ltr, GfxCanvas(bmp), Size(rw.toFloat(), rh.toFloat())) {
            withTransform({ scale(rw / sw.toFloat(), rh / sh.toFloat(), Offset.Zero) }) {
                drawDabSet(render, fresh, rgb, BlendMode.SrcOver)
            }
        }
        liveStamped = stable
    }

    val layerBlend = when {
        s.erase -> BlendMode.DstOut
        s.mode == 1 -> BlendMode.SrcAtop
        s.mode == 2 -> BlendMode.DstOver
        else -> BlendMode.SrcOver
    }
    val sheet = Rect(0f, 0f, sw.toFloat(), sh.toFloat())
    val paint = Paint()
    paint.alpha = source.alpha
    paint.blendMode = layerBlend
    drawContext.canvas.saveLayer(sheet, paint)
    drawImage(
        bmp, srcOffset = IntOffset.Zero, srcSize = IntSize(rw, rh),
        dstOffset = IntOffset.Zero, dstSize = IntSize(sw, sh), filterQuality = FilterQuality.Medium,
    )
    drawDabSet(render, dabs.subList(stable, dabs.size), rgb, BlendMode.SrcOver)
    if (render.grain > 0f) drawGrain(render.grain, render.grainKind, sheet)
    drawContext.canvas.restore()
}

// ---------------------------------------------------------------------------------------------
// Preenchimentos (balde), máscaras de borracha e imagens (seleção do laço, importação)
// ---------------------------------------------------------------------------------------------

/** Bitmap do preenchimento: células inteiras (píxeis nítidos, sem desfocar). */
private fun fillBitmap(f: FillRegion, argb: Int): ImageBitmap {
    val mask = f.decode()
    val px = IntArray(f.w * f.h)
    for (i in px.indices) if (mask[i]) px[i] = argb
    val bmp = Bitmap.createBitmap(f.w, f.h, Bitmap.Config.ARGB_8888)
    bmp.setPixels(px, 0, f.w, 0, 0, f.w, f.h)
    return bmp.asImageBitmap()
}

/**
 * Desenha a máscara com transformação exata, em píxeis nítidos (filtro "nenhum", sem suavização ao ampliar).
 * A camada do preenchimento fica sempre por baixo da tinta (ver [drawElements]); aqui só há borracha, "dentro" ou normal.
 */
internal fun DrawScope.drawFillElement(s: BrushStroke, tint: Color?, useCache: Boolean) {
    val f = s.fill ?: return
    val cached = f.cache as? ImageBitmap
    val img = cached ?: fillBitmap(f, s.colorArgb).also { if (useCache) f.cache = it }
    val filter = if (tint != null) ColorFilter.tint(tint, BlendMode.SrcIn) else null
    val blend = when {
        s.erase -> BlendMode.DstOut
        s.mode == 1 -> BlendMode.SrcAtop
        else -> BlendMode.SrcOver
    }
    val size = IntSize(img.width, img.height)
    withTransform({ translate(f.x * f.unit, f.y * f.unit); scale(f.unit, f.unit, Offset.Zero) }) {
        drawImage(
            img, srcOffset = IntOffset.Zero, srcSize = size, dstOffset = IntOffset.Zero, dstSize = size,
            colorFilter = filter, blendMode = blend, filterQuality = FilterQuality.None,
        )
    }
}

/**
 * Desenha uma imagem da folha (seleção do laço, importação). Escolhe a versão da imagem cuja resolução fica mais
 * perto da que a saída precisa ([ImageScale]): uma seleção levantada a 2–4× e vista a 1× usa a versão reduzida
 * (média 2×2) em vez de amostrar píxeis soltos, por isso não há serrilhado. Ao ampliar usa a original.
 */
internal fun DrawScope.drawImageData(im: ImageData, tint: Color?, useCache: Boolean) {
    val m = im.m
    val level = ImageMips.levelFor(m.scaleFactor * ImageScale.current())
    val bmp = ImageMips.get(im.source, level, useCache) ?: return
    val img = bmp.asImageBitmap()
    val matrix = Matrix(floatArrayOf(m.a, m.b, 0f, 0f, m.c, m.d, 0f, 0f, 0f, 0f, 1f, 0f, m.tx, m.ty, 0f, 1f))
    val filter = if (tint != null) ColorFilter.tint(tint, BlendMode.SrcIn) else null
    // A versão reduzida tem 1/2^nível dos píxeis: amplia-se de volta para ocupar o mesmo espaço.
    val up = (1 shl level).toFloat()
    withTransform({
        transform(matrix)
        if (level > 0) scale(up, up, Offset.Zero)
    }) { drawImage(img, colorFilter = filter) }
}

internal fun DrawScope.drawElement(s: BrushStroke, tint: Color?, useCache: Boolean) {
    val im = s.image
    if (im != null) drawImageData(im, tint, useCache)
    else if (s.fill != null) drawFillElement(s, tint, useCache)
    else drawInk(s, tint, useCache)
}

/**
 * Elementos de um desenho, pela ordem em que foram feitos.
 * Se houver preenchimentos, desenha em dois grupos: primeiro os preenchimentos (por baixo), depois a tinta (por cima).
 * As borrachas entram nos dois grupos, cada um pela ordem do tempo: uma borracha feita ANTES de um preenchimento
 * não o apaga (pintar sobre uma zona apagada funciona) e uma feita DEPOIS apaga-o, como seria de esperar.
 */
internal fun DrawScope.drawElements(
    strokes: List<BrushStroke>,
    tint: Color?,
    useCache: Boolean,
    selected: Set<Int>? = null,
    selTransform: ((DrawTransform) -> Unit)? = null,
) {
    fun one(i: Int) {
        val s = strokes[i]
        if (selected != null && selTransform != null && i in selected) {
            withTransform({ selTransform(this) }) { drawElement(s, tint, useCache) }
        } else {
            drawElement(s, tint, useCache)
        }
    }
    if (strokes.none { it.fill != null }) {
        for (i in strokes.indices) one(i)
        return
    }
    val all = Rect(-1e7f, -1e7f, 1e7f, 1e7f)
    drawContext.canvas.saveLayer(all, Paint())
    for (i in strokes.indices) {
        val s = strokes[i]
        if (s.fill != null || s.erase) one(i)
    }
    drawContext.canvas.restore()
    drawContext.canvas.saveLayer(all, Paint())
    for (i in strokes.indices) if (strokes[i].fill == null || strokes[i].erase) one(i)
    drawContext.canvas.restore()
}

/**
 * Camadas de um frame, de baixo para cima, cada uma isolada (opacidade da camada e borracha só afetam a própria).
 * [kind] filtra por tipo de camada (null = todas). [live] é o traço em curso, desenhado na camada [liveLayerId].
 * Com [useCache] (editor): até ao zoom em que a imagem em cache ainda tem resolução suficiente a camada vem da
 * imagem (rápido); com mais zoom desenha-se em vetor, sempre nítido, só com os traços que estão no ecrã.
 * Sem [useCache] (exportação, balde) desenha-se tudo em vetor.
 */
internal fun DrawScope.drawFrameLayers(
    project: Project,
    frameId: Long,
    sw: Float,
    sh: Float,
    kind: LayerKind?,
    tint: Color?,
    useCache: Boolean,
    live: BrushStroke? = null,
    liveLayerId: Long = -1L,
    selLayerId: Long = -1L,
    selected: Set<Int>? = null,
    selTransform: ((DrawTransform) -> Unit)? = null,
) {
    // Resolução da imagem em cache, em pixels por unidade da folha, e zoom a partir do qual ficaria pixelizada.
    val perfT0 = System.nanoTime()
    val rasterScale = min(1f, RASTER_MAX_SIDE.toFloat() / max(sw, sh))
    val cleanZoom = StudioRender.view.scale <= rasterScale * 1.02f
    // Zona visível em unidades da folha (só usada acima de 100% de zoom, no ecrã).
    var visX0 = 0f
    var visY0 = 0f
    var visX1 = 0f
    var visY1 = 0f
    if (useCache && !cleanZoom && size.width > 0f && size.height > 0f) {
        val v = StudioRender.view
        val c = listOf(
            v.screenToProject(Point(0f, 0f)), v.screenToProject(Point(size.width, 0f)),
            v.screenToProject(Point(0f, size.height)), v.screenToProject(Point(size.width, size.height)),
        )
        visX0 = c.minOf { it.x }
        visX1 = c.maxOf { it.x }
        visY0 = c.minOf { it.y }
        visY1 = c.maxOf { it.y }
    }
    val zoomRaster = useCache && !cleanZoom && visX1 > visX0 && visY1 > visY0
    if (zoomRaster) StudioRender.redrawTick  // lido para o ecrã se redesenhar enquanto a imagem do zoom se faz
    for (l in project.layers) {
        if (!l.visible) continue
        if (kind != null && l.kind != kind) continue
        // Layers com rig vivo mostram, nos frames vazios, o desenho do bind deformado pelos ossos (ver RigArt).
        val warp = RigArt.warpFor(project, l, frameId, sw.roundToInt(), sh.roundToInt())
        val strokes = if (warp != null) warp.art else l.drawingAt(frameId)?.strokes ?: emptyList()
        val hasLive = live != null && l.id == liveLayerId
        if (strokes.isEmpty() && !hasLive) continue
        val opacity = l.opacityPercent / 100f
        val cacheable = useCache && cleanZoom && strokes.isNotEmpty() && (selected == null || l.id != selLayerId)
        // Camada de composição (um buffer do tamanho da folha, limpo e fundido a cada imagem) só quando é preciso: um traço ao vivo
        // (a borracha apaga contra a camada) ou desenho em vetor. Uma imagem já composta (cache ou deformada pelos ossos) desenha-se
        // direto com a opacidade da camada: o resultado é igual e poupa-se a largura de banda do ecrã em 720p/HD.
        val zoomPath = zoomRaster && warp == null && strokes.isNotEmpty() && (selected == null || l.id != selLayerId)
        val needLayer = hasLive || !(warp != null || cacheable || zoomPath)
        val a = if (needLayer) 1f else opacity
        if (needLayer) {
            val paint = Paint()
            paint.alpha = opacity
            drawContext.canvas.saveLayer(Rect(0f, 0f, sw, sh), paint)
        }
        if (warp != null) {
            val bmp = rasterFor(l.id, warp.bindFrameId, warp.art, sw.roundToInt(), sh.roundToInt(), rig = true).bmp
            drawWarpedRaster(bmp, warp, sw, sh, tint, a)
        } else if (cacheable) {
            val r = rasterFor(l.id, frameId, strokes, sw.roundToInt(), sh.roundToInt())
            val filter = if (tint != null) ColorFilter.tint(tint, BlendMode.SrcIn) else null
            drawImage(
                r.bmp, srcOffset = IntOffset.Zero, srcSize = IntSize(r.bmp.width, r.bmp.height),
                dstOffset = IntOffset.Zero, dstSize = IntSize(r.sw, r.sh),
                alpha = a, colorFilter = filter, filterQuality = FilterQuality.Medium,
            )
        } else if (zoomPath) {
            val vr = viewRasterFor(l.id, frameId, strokes, sw.roundToInt(), sh.roundToInt(), visX0, visY0, visX1, visY1, StudioRender.view.scale)
            if (!viewReady) {
                // Imagem do zoom ainda a ser feita aos poucos: mostra-se a imagem da folha (nítida só até 100%) por baixo.
                val r = rasterFor(l.id, frameId, strokes, sw.roundToInt(), sh.roundToInt())
                val filter = if (tint != null) ColorFilter.tint(tint, BlendMode.SrcIn) else null
                drawImage(
                    r.bmp, srcOffset = IntOffset.Zero, srcSize = IntSize(r.bmp.width, r.bmp.height),
                    dstOffset = IntOffset.Zero, dstSize = IntSize(r.sw, r.sh),
                    alpha = a, colorFilter = filter, filterQuality = FilterQuality.Medium,
                )
            }
            if (vr != null && (viewReady || a >= 0.999f)) {
                val filter = if (tint != null) ColorFilter.tint(tint, BlendMode.SrcIn) else null
                withTransform({ translate(vr.x, vr.y); scale(vr.w / vr.bmp.width, vr.h / vr.bmp.height, Offset.Zero) }) {
                    drawImage(vr.bmp, alpha = a, colorFilter = filter, filterQuality = FilterQuality.Medium)
                }
            }
        } else {
            val shown = if (useCache && selected == null) cullStrokes(strokes) else strokes
            drawElements(shown, tint, useCache, if (l.id == selLayerId) selected else null, selTransform)
        }
        if (live != null && hasLive) drawLiveStroke(live, tint, useCache && cleanZoom, sw.roundToInt(), sh.roundToInt(), l.id)
        if (needLayer) drawContext.canvas.restore()
    }
    if (useCache) PerfStats.record("Folha: desenhar camadas", System.nanoTime() - perfT0)
}

/** Onion skin: o frame vizinho desenhado numa só camada colorida com opacidade [alpha] (uma composição por frame). */
internal fun DrawScope.drawOnionFrame(project: Project, frameId: Long, sw: Float, sh: Float, tint: Color, alpha: Float) {
    val paint = Paint()
    paint.alpha = alpha
    drawContext.canvas.saveLayer(Rect(0f, 0f, sw, sh), paint)
    drawFrameLayers(project, frameId, sw, sh, LayerKind.DRAWING, tint.copy(alpha = 1f), true)
    drawContext.canvas.restore()
}

private class Thumb(val strokes: List<BrushStroke>, val w: Int, val h: Int, val bmp: ImageBitmap)

/** Miniaturas já desenhadas (LRU): a timeline redesenha-se ao rolar/tocar e não deve refazer cada desenho em vetor de cada vez. */
private val thumbCache = object : LinkedHashMap<Int, Thumb>(64, 0.75f, true) {
    override fun removeEldestEntry(eldest: MutableMap.MutableEntry<Int, Thumb>?): Boolean = size > 400
}

/** Miniatura de um desenho (para as células da timeline). O DrawScope deve ter o tamanho da miniatura. Desenha-se uma vez por lista de traços. */
internal fun DrawScope.drawThumbnail(strokes: List<BrushStroke>, sw: Float, sh: Float) {
    val w = max(1, size.width.roundToInt())
    val h = max(1, size.height.roundToInt())
    if (strokes.isEmpty() || sw <= 0f || sh <= 0f) return
    val key = System.identityHashCode(strokes) * 31 + w * 7 + h
    var t = thumbCache[key]
    if (t == null || t.strokes !== strokes || t.w != w || t.h != h) {
        val perfT0 = System.nanoTime()
        val k = w / sw
        val bmp = ImageBitmap(w, h)
        ImageScale.with(k) {
            CanvasDrawScope().draw(Density(1f), LayoutDirection.Ltr, GfxCanvas(bmp), Size(w.toFloat(), h.toFloat())) {
                withTransform({ scale(k, k, Offset.Zero) }) {
                    clipRect(0f, 0f, sw, sh) {
                        drawContext.canvas.saveLayer(Rect(0f, 0f, sw, sh), Paint())
                        drawElements(strokes, null, true)
                        drawContext.canvas.restore()
                    }
                }
            }
        }
        PerfStats.record("Miniatura da timeline (criar)", System.nanoTime() - perfT0)
        t = Thumb(strokes, w, h, bmp)
        thumbCache[key] = t
    }
    drawImage(t.bmp, srcOffset = IntOffset.Zero, srcSize = IntSize(w, h), dstOffset = IntOffset.Zero, dstSize = IntSize(w, h), filterQuality = FilterQuality.Medium)
}

/** Renderiza o frame (todas as camadas visíveis) para um bitmap. Seguro fora da thread principal com useCache=false. */
internal fun renderComposite(
    project: Project,
    frameIndex: Int,
    sw: Int,
    sh: Int,
    outW: Int,
    outH: Int,
    background: Color?,
    useCache: Boolean,
): ImageBitmap {
    val bmp = ImageBitmap(outW, outH)
    val canvas = GfxCanvas(bmp)
    ImageScale.with(outW / sw.toFloat()) {
        CanvasDrawScope().draw(Density(1f), LayoutDirection.Ltr, canvas, Size(outW.toFloat(), outH.toFloat())) {
            if (background != null) drawRect(background)
            withTransform({ scale(outW / sw.toFloat(), outH / sh.toFloat(), Offset.Zero) }) {
                clipRect(0f, 0f, sw.toFloat(), sh.toFloat()) {
                    drawFrameLayers(project, project.frameIds[frameIndex], sw.toFloat(), sh.toFloat(), null, null, useCache)
                }
            }
        }
    }
    return bmp
}

/** Guarda em [s] o desenho que o motor já calculou ao vivo: ao levantar a caneta o traço fica exatamente como se viu. */
internal fun attachAbRender(s: BrushStroke, key: FloatArray) {
    s.renderCache = InkRender(emptyList(), null, null, 0f, 0f, null, 0f, GrainKind.PAPER, myDabs = key)
}

/** Pré-visualização de um pincel/borracha: uma onda desenhada com a predefinição indicada. */
internal fun DrawScope.drawBrushSample(preset: BrushPreset, width: Float, opacity: Float, ink: Color) {
    val abId = AnimBrushes.find(preset.id)
    if (abId != null) {
        if (preset.kind == BrushKind.ERASER) drawRect(StudioColors.Accent.copy(alpha = 0.85f))
        drawAnimBrushSample(abId, preset, width, opacity, ink)
        return
    }
    val w = size.width
    val h = size.height
    val pad = h * 0.3f
    val pts = List(48) { i ->
        val t = i / 47f
        Point(pad + t * (w - 2f * pad), h / 2f + sin(t * 2f * PI.toFloat()) * h * 0.2f)
    }
    val wd = width.coerceIn(1f, h * 0.5f)
    val erase = preset.kind == BrushKind.ERASER
    if (erase) drawRect(StudioColors.Accent.copy(alpha = 0.85f))
    val argb = if (erase) Color.Black.copy(alpha = opacity).toArgb() else ink.copy(alpha = opacity).toArgb()
    drawInk(BrushStroke(pts, argb, wd, erase, null, preset.taper, preset.hardness, preset.id, 0), null, false)
}
