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
        speedSize: Float, speedAlpha: Float, seed: Int,
    ): List<Stamp> {
        val n = points.size
        val pr = FloatArray(n) { points[it].p }
        val tm = FloatArray(n) { points[it].t }
        val params = floatArrayOf(width, spacing, jitter, minSize, minAlpha, 1f, 1f, 90f, tipMin, 9f, speedSize, speedAlpha, 1f, seed.toFloat())
        return stamps(NativeNib.nGenNib(xy(points), pr, tm, n, params))
    }

    /**
     * Toques redondos ao longo do traço (aerógrafo, aguarela, brilho, cerdas). [spacingFrac] é a distância entre
     * toques como fração do diâmetro; com [taper] > 0 o tamanho diminui nas pontas (mais com a mão rápida). A rotação de cada
     * toque é a direção do traço (usada pelos pincéis de cerdas).
     */
    fun dabs(points: List<Point>, width: Float, taper: Float, spacingFrac: Float): List<Stamp> {
        if (points.isEmpty()) return emptyList()
        val t = taper.coerceIn(0f, 1f)
        if (t < 0.05f) return stamps(NativeStudio.nGenDabs(xy(points), points.size, width, 0f, spacingFrac))
        return nib(points, width, spacingFrac, 0f, (1f - 0.9f * t).coerceAtLeast(0.08f), 1f, 1.2f, 0f, 0f, 0)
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
    ): List<Stamp> {
        if (points.isEmpty()) return emptyList()
        return nib(points, width, spacingFrac, jitter, 0.15f, minAlpha, (fadeFactor * 0.5f).coerceAtLeast(1f), 0f, 0f, seed)
    }
}
