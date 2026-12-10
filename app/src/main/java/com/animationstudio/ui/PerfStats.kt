package com.animationstudio.ui

import java.util.Locale

/**
 * Medições leves de desempenho (tempo de desenhar a folha, de criar imagens em cache, miniaturas…), para se ver no menu
 * ("Diagnóstico de desempenho") onde o app gasta tempo no aparelho em vez de adivinhar. Guarda só somas e as últimas 240
 * amostras de cada medida; custa uma leitura do relógio por medição.
 */
internal object PerfStats {
    private class Series {
        var n = 0L
        var sum = 0L
        var max = 0L
        var over = 0L
        val ring = LongArray(240)
        var pos = 0
        var filled = 0
    }

    private val series = LinkedHashMap<String, Series>()

    /** 16,7 ms: o limite de uma imagem a 60 fps. */
    private const val FRAME_NS = 16_700_000L

    @Synchronized
    fun record(name: String, ns: Long) {
        val s = series.getOrPut(name) { Series() }
        s.n++
        s.sum += ns
        if (ns > s.max) s.max = ns
        if (ns > FRAME_NS) s.over++
        s.ring[s.pos] = ns
        s.pos = (s.pos + 1) % s.ring.size
        if (s.filled < s.ring.size) s.filled++
    }

    inline fun <T> time(name: String, block: () -> T): T {
        val t0 = System.nanoTime()
        try {
            return block()
        } finally {
            record(name, System.nanoTime() - t0)
        }
    }

    @Synchronized
    fun reset() {
        series.clear()
    }

    /** Texto para mostrar/copiar: por medida, quantas vezes, média, p95, máximo e quantas passaram de 16,7 ms. */
    @Synchronized
    fun report(): String {
        val sb = StringBuilder()
        if (series.isEmpty()) sb.append("Ainda sem medições: use o app (desenhe, amplie, reproduza) e volte aqui.\n")
        for ((name, s) in series) {
            val copy = s.ring.copyOf(s.filled)
            copy.sort()
            val p95 = if (copy.isEmpty()) 0L else copy[((copy.size - 1) * 95) / 100]
            sb.append(
                String.format(
                    Locale.US, "%s\n  %d vezes · média %.1f ms · p95 %.1f ms · máx %.1f ms · %d acima de 16,7 ms\n",
                    name, s.n, s.sum / s.n / 1e6, p95 / 1e6, s.max / 1e6, s.over,
                ),
            )
        }
        val rt = Runtime.getRuntime()
        val mb = 1024L * 1024L
        sb.append(String.format(Locale.US, "Memória: %d MB usados de %d MB\n", (rt.totalMemory() - rt.freeMemory()) / mb, rt.maxMemory() / mb))
        return sb.toString()
    }
}
