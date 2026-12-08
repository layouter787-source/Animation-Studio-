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

    @Test fun rigDeformationPreservesPressureAndTimestamp() {
        val source = listOf(
            Point(10f, 20f, 0.18f, 12f),
            Point(30f, 40f, 0.72f, 26f),
            Point(50f, 60f, 1f, 44f),
        )
        val warped = applyRigDeformedPositions(
            source,
            floatArrayOf(-5f, 25f, 15f, 55f, 35f, 75f),
        )
        assertEquals(3, warped.size)
        assertEquals(-5f, warped[0].x)
        assertEquals(25f, warped[0].y)
        for (i in source.indices) {
            assertEquals(source[i].p, warped[i].p)
            assertEquals(source[i].t, warped[i].t)
        }
    }

    @Test fun skinningKeepsPressureAndTimestampOnTemporaryDenseGeometry() {
        val source = listOf(
            Point(0f, 0f, 0.2f, 0f),
            Point(80f, 40f, 0.8f, 100f),
            Point(120f, 50f, 1f, 180f),
        )
        val dense = densifyRigPolyline(source, maxSpacing = 8f)
        assertTrue(dense.size > source.size)
        val deformed = FloatArray(dense.size * 2) { it.toFloat() * 1.5f }
        val mapped = applyRigDeformedPositions(dense, deformed)
        assertEquals(dense.size, mapped.size)
        for (index in dense.indices) {
            assertEquals(deformed[index * 2], mapped[index].x)
            assertEquals(deformed[index * 2 + 1], mapped[index].y)
            assertEquals(dense[index].p, mapped[index].p)
            assertEquals(dense[index].t, mapped[index].t)
        }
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
