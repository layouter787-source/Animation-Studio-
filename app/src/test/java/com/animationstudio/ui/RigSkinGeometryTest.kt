package com.animationstudio.ui

import com.animationstudio.domain.Point
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class RigSkinGeometryTest {
    @Test fun subdividesLongSegmentsAndPreservesEndpointsAndPressure() {
        val source = listOf(
            Point(0f, 0f, 0.2f, 0f),
            Point(80f, 40f, 1f, 100f),
        )

        val dense = densifyRigPolyline(source, maxSpacing = 8f)

        assertTrue("um segmento de 89 px precisa de vértices internos", dense.size > 2)
        assertEquals(source.first(), dense.first())
        assertEquals(source.last(), dense.last())
        val middle = dense[dense.size / 2]
        assertTrue(middle.x in 0f..80f)
        assertTrue(middle.y in 0f..40f)
        assertTrue(middle.p in 0.2f..1f)
        assertTrue(middle.t in 0f..100f)
    }

    @Test fun retainsOriginalVerticesWhenPointBudgetIsReached() {
        val source = List(200) { i -> Point(i.toFloat() * 100f, 0f, 1f, i.toFloat()) }
        val dense = densifyRigPolyline(source, maxSpacing = 1f, maxPoints = 250)

        assertTrue(dense.size <= 250)
        assertEquals(source.first(), dense.first())
        assertEquals(source.last(), dense.last())
        for (point in source) assertTrue(dense.contains(point))
    }
}
