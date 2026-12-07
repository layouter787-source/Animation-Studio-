package com.animationstudio.domain

/** Um carimbo: centro, tamanho (diâmetro/comprimento), rotação do eixo da forma (rad) e opacidade relativa. */
class Stamp(val x: Float, val y: Float, val size: Float, val rotation: Float, val alpha: Float)

/**
 * Gera, de forma determinística (mesma semente = mesmo resultado), os carimbos e os toques ao longo de um traço.
 * Toda a geometria vive no C++ (studio_brush.hpp); aqui só se prepara a chamada e se devolvem os toques.
 */
object StampGeometry {
    const val MAX_STAMPS = 20000

    private fun xy(points: List<Point>): FloatArray {
        val a = FloatArray(points.size * 2)
        for (i in points.indices) { a[2 * i] = points[i].x; a[2 * i + 1] = points[i].y }
        return a
    }

    private fun stamps(f: FloatArray): List<Stamp> {
        val n = f.size / 5
        val out = ArrayList<Stamp>(n)
        for (i in 0 until n) out.add(Stamp(f[5 * i], f[5 * i + 1], f[5 * i + 2], f[5 * i + 3], f[5 * i + 4]))
        return out
    }

    /** Código da classe de carimbo do C++ (ver Kind em studio_brush.hpp). */
    private fun kind(s: StampShape): Int = when (s) {
        StampShape.NONE -> 0
        StampShape.GRAIN -> 1
        StampShape.DOT -> 2
        StampShape.LEAF -> 3
        StampShape.GRASS -> 4
        StampShape.STAR -> 5
        StampShape.HAIR -> 6
        StampShape.NEEDLE -> 7
        StampShape.PETAL -> 8
        StampShape.FLAKE -> 9
        StampShape.STREAK -> 10
        StampShape.RAIN -> 11
        StampShape.BOLT -> 12
        StampShape.TWIG -> 13
        StampShape.DASH -> 14
        StampShape.LINE, StampShape.ARROW, StampShape.WAVE, StampShape.ZIGZAG, StampShape.SCRATCH -> 20
        StampShape.CONIFER, StampShape.ROUNDTREE, StampShape.BAMBOO, StampShape.CACTUS, StampShape.FERN,
        StampShape.FLAME, StampShape.DROPLET, StampShape.MOUNTAIN, StampShape.CROWN, StampShape.HEART -> 21
        StampShape.SQUARE, StampShape.TRIANGLE, StampShape.DIAMOND, StampShape.HEXAGON, StampShape.CROSS,
        StampShape.RING, StampShape.BRICK, StampShape.PUFF, StampShape.BUBBLE -> 22
        StampShape.SPLAT, StampShape.FLOWER, StampShape.SPIRAL, StampShape.ROCK, StampShape.BURST, StampShape.STAR5 -> 23
    }

    fun generate(points: List<Point>, width: Float, preset: BrushPreset, seed: Int): List<Stamp> {
        if (points.isEmpty() || preset.stamp == StampShape.NONE) return emptyList()
        return stamps(
            NativeStudio.nGenStamps(xy(points), points.size, width, kind(preset.stamp), preset.density, preset.scatter, preset.spacing, preset.sizeJitter, seed),
        )
    }

    /**
     * Toques com pontas naturais (C++: studio_nib.hpp). A espessura e a opacidade das pontas dependem da distância às pontas; o
     * comprimento da ponta, da velocidade do traço (o tempo de cada ponto): rápido = ponta longa e fina; lento = ponta curta.
     * O corpo do traço não varia com a velocidade (a velocidade bruta da mão faria a espessura ondular).
     * [minSize] = tamanho da ponta (fração da espessura), [minAlpha] = opacidade na ponta, [tipMin] = comprimento mínimo da ponta
     * em espessuras.
     */
    private fun nib(
        points: List<Point>, width: Float, spacing: Float, jitter: Float, minSize: Float, minAlpha: Float, tipMin: Float,
        speedSize: Float, speedAlpha: Float, pressureAlpha: Float, seed: Int,
        startTip: Float = 1f, endTip: Float = 1f,
    ): List<Stamp> {
        val n = points.size
        val pr = FloatArray(n) { points[it].p }
        val tm = FloatArray(n) { points[it].t }
        val params = floatArrayOf(
            width, spacing, jitter, minSize, minAlpha, startTip, endTip, 90f, tipMin, 9f,
            speedSize, speedAlpha, pressureAlpha.coerceIn(0f, 1f), 1f, seed.toFloat(),
        )
        return stamps(NativeNib.nGenNib(xy(points), pr, tm, n, params))
    }

    /**
     * Toques redondos de largura constante. Só varia a opacidade por toque; a pressão e a velocidade não alteram o diâmetro.
     * É usado no lineart para criar variação de tinta sem engrossar a linha.
     */
    fun flowDabs(points: List<Point>, width: Float, spacingFrac: Float, pressureFlow: Float, speedFlow: Float): List<Stamp> {
        if (points.isEmpty()) return emptyList()
        return nib(
            points, width, spacingFrac, 0f, 1f, 1f, 1.2f,
            0f, speedFlow.coerceIn(0f, 1f), pressureFlow.coerceIn(0f, 1f), 0,
            startTip = 0f, endTip = 0f,
        )
    }

    /** Multiplica a opacidade dos carimbos existentes pela pressão e velocidade de cada região da linha. */
    fun applyFlow(points: List<Point>, source: List<Stamp>, pressureFlow: Float, speedFlow: Float): List<Stamp> {
        val pf = pressureFlow.coerceIn(0f, 1f)
        val sf = speedFlow.coerceIn(0f, 1f)
        if (source.isEmpty() || (pf < 0.001f && sf < 0.001f) || points.isEmpty()) return source
        if (points.size == 1) {
            val factor = 1f - pf * (1f - points[0].p.coerceIn(0f, 1f))
            return source.map { Stamp(it.x, it.y, it.size, it.rotation, (it.alpha * factor).coerceIn(0f, 1f)) }
        }
        val n = points.size
        val arc = FloatArray(n)
        val time = FloatArray(n)
        val pressure = FloatArray(n)
        var hasTime = false
        for (i in 0 until n) {
            if (i > 0) arc[i] = arc[i - 1] + kotlin.math.hypot(points[i].x - points[i - 1].x, points[i].y - points[i - 1].y)
            time[i] = points[i].t
            pressure[i] = points[i].p.coerceIn(0f, 1f)
            if (i > 0 && time[i] - time[i - 1] > 0.01f) hasTime = true
        }
        if (!hasTime) for (i in 0 until n) time[i] = i * 8f
        val speed = FloatArray(n)
        var lo = 0
        var hi = 0
        for (i in 0 until n) {
            while (lo < i && time[i] - time[lo] > 20f) lo++
            if (hi < i) hi = i
            while (hi + 1 < n && time[hi + 1] - time[i] <= 20f) hi++
            val dt = time[hi] - time[lo]
            speed[i] = if (dt > 0.001f) (arc[hi] - arc[lo]) / dt else 0f
        }
        val out = ArrayList<Stamp>(source.size)
        var seg = 0
        for (i in source.indices) {
            val at = if (source.size <= 1) 0f else arc.last() * i / (source.size - 1).toFloat()
            while (seg + 1 < n - 1 && arc[seg + 1] < at) seg++
            val span = (arc[seg + 1] - arc[seg]).coerceAtLeast(1e-5f)
            val u = ((at - arc[seg]) / span).coerceIn(0f, 1f)
            val p = pressure[seg] + (pressure[seg + 1] - pressure[seg]) * u
            val v = speed[seg] + (speed[seg + 1] - speed[seg]) * u
            val speed01 = ((v - 0.4f) / 1.6f).coerceIn(0f, 1f)
            val factor = (1f - pf * (1f - p)) * (1f - sf * speed01 * 0.5f)
            val stamp = source[i]
            out.add(Stamp(stamp.x, stamp.y, stamp.size, stamp.rotation, (stamp.alpha * factor).coerceIn(0f, 1f)))
        }
        return out
    }

    /**
     * Toques redondos ao longo do traço (aerógrafo, aguarela, brilho, cerdas). [spacingFrac] é a distância entre
     * toques como fração do diâmetro; com [taper] > 0 o tamanho diminui nas pontas (mais com a mão rápida). A rotação de cada
     * toque é a direção do traço (usada pelos pincéis de cerdas).
     */
    fun dabs(
        points: List<Point>, width: Float, taper: Float, spacingFrac: Float,
        pressureFlow: Float = 0f, speedFlow: Float = 0f,
    ): List<Stamp> {
        if (points.isEmpty()) return emptyList()
        val t = taper.coerceIn(0f, 1f)
        val tapered = t >= 0.05f
        return nib(
            points, width, spacingFrac, 0f,
            if (tapered) (1f - 0.9f * t).coerceAtLeast(0.08f) else 1f,
            1f, 1.2f, 0f, speedFlow, pressureFlow, 0,
            startTip = if (tapered) 1f else 0f,
            endTip = if (tapered) 1f else 0f,
        )
    }

    /**
     * Toques de um lápis ou carvão: posição e tamanho ligeiramente irregulares ([jitter]); o traço começa e acaba em ponta
     * ([minAlpha] = opacidade na ponta; [fadeFactor] = comprimento mínimo da ponta, em espessuras / 2), mais curta ou mais
     * longa conforme a velocidade da mão. Determinístico para a mesma [seed].
     */
    fun penDabs(
        points: List<Point>,
        width: Float,
        spacingFrac: Float,
        fadeFactor: Float,
        minAlpha: Float,
        jitter: Float,
        seed: Int,
        pressureFlow: Float = 0f,
        speedFlow: Float = 0f,
    ): List<Stamp> {
        if (points.isEmpty()) return emptyList()
        return nib(
            points, width, spacingFrac, jitter, 0.15f, minAlpha, (fadeFactor * 0.5f).coerceAtLeast(1f),
            0f, speedFlow, pressureFlow, seed,
        )
    }
}
