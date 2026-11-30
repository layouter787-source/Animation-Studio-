package com.animationstudio.ui

import com.animationstudio.domain.GrainKind
import kotlin.math.PI
import kotlin.math.floor
import kotlin.math.hypot
import kotlin.math.max
import kotlin.math.sin

/**
 * Textura do grão do papel (256x256, 0..1), a mesma de Render.kt, para o motor da GPU a usar sem passar pelo desenho do Compose.
 * (Cópia dos geradores de Render.kt: se mudarem lá, mudar aqui também, ou ligar Render.kt a este ficheiro.)
 */
internal object GrainTextures {
    private val cache = java.util.concurrent.ConcurrentHashMap<GrainKind, FloatArray>()

    fun get(kind: GrainKind): FloatArray = cache.getOrPut(kind) { generateTexture(kind, 256) }
}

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
