package com.animationstudio.domain

import kotlin.math.max

/**
 * Resultado do Smart Element Selection.
 * confidence é uma heurística geométrica: nunca deve ser apresentada como certeza semântica.
 */
data class SmartElementSelectionResult(
    val found: Boolean,
    val ambiguous: Boolean,
    val confidence: Float,
    val seedStrokeId: Long,
    val elementKey: Long,
    val strokeIds: List<Long>,
)

/** Geometria imutável usada numa consulta de seleção; não altera o desenho original. */
data class SmartElementStroke(
    val id: Long,
    val points: List<Point>,
    val width: Float,
)

/**
 * Motor nativo independente da varinha mágica raster (studio_elements.hpp).
 * Recebe geometria e IDs dos traços; devolve os traços que formam o grupo ligado mais provável.
 */
object NativeSmartElements {
    init {
        val path = System.getProperty("studio.native.path")
        if (path != null) System.load(path) else System.loadLibrary("animation_engine")
    }

    @JvmStatic external fun nSelectAt(
        ids: LongArray,
        offsets: IntArray,
        xy: FloatArray,
        widths: FloatArray,
        tapX: Float,
        tapY: Float,
        hitRadius: Float,
        touchGap: Float,
        ambiguityDelta: Float,
        visibleJoinScale: Float,
    ): LongArray

    fun selectAt(
        strokes: List<SmartElementStroke>,
        tap: Point,
        hitRadius: Float = 24f,
        touchGap: Float = 1f,
        ambiguityDelta: Float = 3f,
        visibleJoinScale: Float = 0f,
    ): SmartElementSelectionResult {
        if (strokes.isEmpty()) return SmartElementSelectionResult(false, false, 0f, 0, 0, emptyList())
        val ids = LongArray(strokes.size)
        val widths = FloatArray(strokes.size)
        val offsets = IntArray(strokes.size + 1)
        val totalPoints = strokes.sumOf { it.points.size }
        if (totalPoints <= 0 || totalPoints > 2_000_000) {
            return SmartElementSelectionResult(false, false, 0f, 0, 0, emptyList())
        }
        val xy = FloatArray(totalPoints * 2)
        var pointCursor = 0
        for (i in strokes.indices) {
            val stroke = strokes[i]
            if (stroke.id <= 0 || stroke.points.isEmpty()) {
                return SmartElementSelectionResult(false, false, 0f, 0, 0, emptyList())
            }
            ids[i] = stroke.id
            widths[i] = max(0f, stroke.width)
            offsets[i] = pointCursor
            for (p in stroke.points) {
                xy[pointCursor * 2] = p.x
                xy[pointCursor * 2 + 1] = p.y
                pointCursor++
            }
        }
        offsets[strokes.size] = pointCursor

        val raw = nSelectAt(ids, offsets, xy, widths, tap.x, tap.y, hitRadius, touchGap, ambiguityDelta, visibleJoinScale)
        if (raw.size < 6) return SmartElementSelectionResult(false, false, 0f, 0, 0, emptyList())
        val count = raw[5].toInt().coerceIn(0, raw.size - 6)
        return SmartElementSelectionResult(
            found = raw[0] != 0L && count > 0,
            ambiguous = raw[1] != 0L,
            confidence = (raw[2].toFloat() / 1_000_000f).coerceIn(0f, 1f),
            seedStrokeId = raw[3],
            elementKey = raw[4],
            strokeIds = raw.copyOfRange(6, 6 + count).toList(),
        )
    }
}

/**
 * Constrói uma fotografia geométrica do desenho atual de uma camada.
 * Usa o ID persistente de cada traço, guardado no ProjectJson; elementKey continua a ser apenas a chave
 * provisória do grupo inferido e não substitui a identidade do elemento escolhida pelo utilizador.
 */
fun Project.smartElementStrokes(layerId: Long): List<SmartElementStroke> {
    val layer = layers.firstOrNull { it.id == layerId } ?: return emptyList()
    val strokes = layer.drawingAt(currentFrameId)?.strokes ?: return emptyList()
    return strokes.mapNotNull { stroke ->
        if (stroke.erase) return@mapNotNull null
        val geometry = when {
            stroke.image != null -> stroke.image.corners().let { corners ->
                if (corners.size < 3) emptyList() else corners + corners.first()
            }
            stroke.fill != null -> {
                val f = stroke.fill
                val x0 = f.x * f.unit
                val y0 = f.y * f.unit
                val x1 = (f.x + f.w) * f.unit
                val y1 = (f.y + f.h) * f.unit
                listOf(Point(x0, y0), Point(x1, y0), Point(x1, y1), Point(x0, y1), Point(x0, y0))
            }
            stroke.points.isNotEmpty() -> stroke.points
            else -> emptyList()
        }
        if (geometry.isEmpty()) null
        else SmartElementStroke(stroke.persistentId, geometry, max(1f, stroke.width))
    }
}
