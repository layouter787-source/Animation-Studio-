package com.animationstudio.domain

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class NativeStampsTest {
    @Test fun allShapesGenerate() {
        for (k in 0 until NativeStamps.COUNT) {
            val m = NativeStamps.nGenerate(k, 64, 3)
            assertEquals(64 * 64, m.size)
            assertTrue("forma $k vazia", m.any { it.toInt() != 0 })
        }
    }

    @Test fun placeAlongLine() {
        val pts = floatArrayOf(0f, 0f, 1f, 100f, 0f, 1f)
        val o = NativeStamps.nPlace(pts, 2, floatArrayOf(0f, 20f, 0.5f, 0.2f, 0f, 0f, 1f, 0f, 1f))
        assertTrue(o.size >= 6 * 8 && o.size % 6 == 0)
    }

    @Test fun rasterCoversStroke() {
        val pts = floatArrayOf(10f, 50f, 1f, 200f, 50f, 1f)
        val o = NativeStamps.nRaster(pts, 2, floatArrayOf(NativeStamps.TUFT.toFloat(), 40f, 0.5f, 0.2f, 0.3f, 0f, 1f, 0f, 1f))
        assertTrue(o.size > 5)
        assertEquals(5 + o[0] * o[1], o.size)
    }
}
