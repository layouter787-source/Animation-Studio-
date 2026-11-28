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
     * Toques redondos ao longo do traço (aerógrafo, aguarela, brilho, cerdas). [spacingFrac] é a distância entre
     * toques como fração do diâmetro; com [taper] > 0 o tamanho diminui nas pontas. A rotação de cada toque
     * é a direção do traço (usada pelos pincéis de cerdas).
     */
    fun dabs(points: List<Point>, width: Float, taper: Float, spacingFrac: Float): List<Stamp> {
        if (points.isEmpty()) return emptyList()
        return stamps(NativeStudio.nGenDabs(xy(points), points.size, width, taper, spacingFrac))
    }

    /**
     * Toques de um lápis realista: posição e tamanho ligeiramente irregulares ([jitter]) e opacidade que sobe nas pontas
     * ([fadeFactor] em espessuras, [minAlpha] na ponta), sem afinar a espessura. Determinístico para a mesma [seed].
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
        return stamps(NativeStudio.nGenPenDabs(xy(points), points.size, width, spacingFrac, fadeFactor, minAlpha, jitter, seed))
    }
}
