package com.animationstudio.domain

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class SmartElementSelectionTest {
    private fun stroke(id: Long, vararg xy: Float, width: Float = 4f): SmartElementStroke {
        val points = xy.toList().chunked(2).map { Point(it[0], it[1]) }
        return SmartElementStroke(id, points, width)
    }

    @Test fun connectedStrokesAreSelectedAsOneCharacter() {
        val strokes = listOf(
            stroke(1, 0f, 0f, 0f, 30f),
            stroke(2, 0f, 30f, -12f, 45f),
            stroke(3, 0f, 30f, 12f, 45f),
            stroke(4, 0f, 0f, 0f, -18f),
        )
        val result = NativeSmartElements.selectAt(strokes, Point(0f, 15f))
        assertTrue(result.found)
        assertFalse(result.ambiguous)
        assertEquals(setOf(1L, 2L, 3L, 4L), result.strokeIds.toSet())
    }

    @Test fun nearCharactersAreNotAutomaticallyMerged() {
        val strokes = listOf(
            stroke(10, 0f, 0f, 0f, 30f),
            stroke(11, 0f, 30f, -10f, 45f),
            stroke(20, 9f, 0f, 9f, 30f),
            stroke(21, 9f, 30f, 19f, 45f),
        )
        val result = NativeSmartElements.selectAt(
            strokes, Point(4.5f, 15f), hitRadius = 24f, touchGap = 1f, ambiguityDelta = 3f
        )
        assertTrue(result.found)
        assertTrue(result.ambiguous)
        assertEquals(2, result.strokeIds.size)
        assertTrue(result.confidence <= 0.49f)
    }

    @Test fun aCrossingIsReportedAsAmbiguousRatherThanMerged() {
        val strokes = listOf(
            stroke(30, -20f, 0f, 20f, 0f),
            stroke(31, 0f, -20f, 0f, 20f),
        )
        val result = NativeSmartElements.selectAt(strokes, Point(0f, 0f))
        assertTrue(result.found)
        assertTrue(result.ambiguous)
        assertEquals(1, result.strokeIds.size)
    }

    @Test fun distantTapDoesNotSelectAnything() {
        val result = NativeSmartElements.selectAt(
            listOf(stroke(40, 0f, 0f, 10f, 10f)), Point(200f, 200f)
        )
        assertFalse(result.found)
        assertTrue(result.strokeIds.isEmpty())
    }
}
