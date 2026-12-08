package com.animationstudio.domain

import kotlin.math.max
import kotlin.math.min

data class Bounds(val minX: Float, val minY: Float, val maxX: Float, val maxY: Float) {
    val cx: Float get() = (minX + maxX) / 2f
    val cy: Float get() = (minY + maxY) / 2f
    fun union(o: Bounds) = Bounds(min(minX, o.minX), min(minY, o.minY), max(maxX, o.maxX), max(maxY, o.maxY))
}

fun BrushStroke.bounds(): Bounds? {
    val im = image
    if (im != null) return im.bounds()
    val f = fill
    if (f != null) return Bounds(f.x * f.unit, f.y * f.unit, (f.x + f.w) * f.unit, (f.y + f.h) * f.unit)
    if (points.isEmpty()) return null
    // Os pincéis da AnimBrush pintam fora do caminho (ramos, chamas, brilho): a caixa tem de os cobrir.
    val r = width / 2f + (if (brush.startsWith("ab:")) max(48f, width * 2f) else 0f)
    return Bounds(
        points.minOf { it.x } - r, points.minOf { it.y } - r,
        points.maxOf { it.x } + r, points.maxOf { it.y } + r,
    )
}

/** Geometria do laço: ponto dentro de polígono e polígonos dos modos retângulo e elipse. */
object Lasso {
    /** Máximo de píxeis da imagem levantada pelo laço (memória): ~9 milhões = 36 MB em ARGB_8888. */
    const val MAX_LIFT_PIXELS = 9_000_000L

    fun pointInPolygon(p: Point, poly: List<Point>): Boolean = poly.isNotEmpty() && NativeEdit.nPointInPolygon(p.x, p.y, poly.toXy(), poly.size)

    fun rectangle(a: Point, b: Point): List<Point> =
        listOf(Point(a.x, a.y), Point(b.x, a.y), Point(b.x, b.y), Point(a.x, b.y))

    fun ellipse(a: Point, b: Point, steps: Int = 48): List<Point> = NativeEdit.nEllipse(a.x, a.y, b.x, b.y, steps).toPoints()

    fun select(strokes: List<BrushStroke>, polygon: List<Point>): Set<Int> {
        if (polygon.size < 3) return emptySet()
        val out = LinkedHashSet<Int>()
        val poly = polygon.toXy()
        strokes.forEachIndexed { i, s ->
            if (s.fill != null || s.image != null) {
                val b = s.bounds()
                if (b != null && pointInPolygon(Point(b.cx, b.cy), polygon)) out.add(i)
            } else if (s.points.isNotEmpty()) {
                val inside = NativeEdit.nCountInside(poly, polygon.size, s.points.toXy(), s.points.size)
                if (inside * 2 >= s.points.size) out.add(i)
            }
        }
        return out
    }

    fun boundsOf(strokes: List<BrushStroke>, indices: Set<Int>): Bounds? {
        var acc: Bounds? = null
        for (i in indices) {
            val b = strokes.getOrNull(i)?.bounds() ?: continue
            acc = if (acc == null) b else acc.union(b)
        }
        return acc
    }

    /** Fator de super-amostragem (1..8): sobe com o zoom, desce nas seleções grandes (C++: studio_edit.hpp). */
    fun supersample(w: Int, h: Int, zoom: Float): Int = NativeEdit.nSupersample(w, h, zoom)

    /**
     * Máscara do polígono sobre a grelha da caixa (x0, y0, w, h) em unidades da folha, com [k] células por unidade.
     * Regra do enrolamento; uma célula está dentro se o seu centro está dentro. Resultado: (w·k)·(h·k), por linhas.
     * O cálculo é o da seleção em C++ (studio_select.hpp), com a origem da caixa deslocada para (0, 0).
     */
    fun rasterize(polygon: List<Point>, x0: Int, y0: Int, w: Int, h: Int, k: Int): BooleanArray {
        val mw = max(0, w * k)
        val mh = max(0, h * k)
        val out = BooleanArray(mw * mh)
        if (polygon.size < 3 || mw <= 0 || mh <= 0) return out
        val xy = FloatArray(polygon.size * 2)
        for (i in polygon.indices) { xy[2 * i] = polygon[i].x - x0; xy[2 * i + 1] = polygon[i].y - y0 }
        val m = NativeSelect.nPolygon(mw, mh, k, xy, polygon.size)
        if (m.size != out.size) return out
        for (i in out.indices) out[i] = m[i].toInt() != 0
        return out
    }
}
