package com.animationstudio.domain

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class NativeRenderStrokeTest {
    private fun spec(kind: Int, erase: Boolean = false, alpha: Float = 1f, width: Float = 10f): FloatArray {
        val s = FloatArray(25)
        s[0] = kind.toFloat(); s[1] = 255f; s[4] = alpha; s[5] = if (erase) 1f else 0f
        s[7] = width; s[8] = 1f; s[9] = 0f; s[10] = -1f; s[11] = 0.08f; s[12] = 1f
        s[16] = 0.1f; s[17] = 3f; s[18] = 0.1f; s[20] = 1f; s[24] = 1f
        return s
    }

    private val line = floatArrayOf(10f, 32f, 1f, 0f, 90f, 32f, 1f, 50f)

    private fun alphaAt(layer: Long, x: Int, y: Int): Int {
        val px = IntArray(1)
        NativeCanvas.nCopyRect(layer, x, y, x + 1, y + 1, px)
        return px[0] ushr 24
    }

    @Test fun solidStrokeIsPaintedAndUndoable() {
        val l = NativeCanvas.nLayerCreate(100, 64)
        val r = NativeCanvas.nRenderStroke(l, spec(0), line, 2, true)
        assertTrue(r[2] > r[0] && r[3] > r[1])
        assertEquals(255, alphaAt(l, 50, 32))
        assertEquals(0, alphaAt(l, 50, 5))
        NativeCanvas.nUndo(l)
        assertEquals(0, alphaAt(l, 50, 32))
        NativeCanvas.nRedo(l)
        assertEquals(255, alphaAt(l, 50, 32))
        NativeCanvas.nLayerDestroy(l)
    }

    @Test fun eraseRemovesAndGroupOpacityApplies() {
        val l = NativeCanvas.nLayerCreate(100, 64)
        NativeCanvas.nRenderStroke(l, spec(0, alpha = 0.5f), line, 2, false)
        val a = alphaAt(l, 50, 32)
        assertTrue("alpha $a", a in 120..135)
        NativeCanvas.nRenderStroke(l, spec(0, erase = true, width = 20f), line, 2, false)
        assertEquals(0, alphaAt(l, 50, 32))
        NativeCanvas.nLayerDestroy(l)
    }

    @Test fun everyKindPaintsSomething() {
        for (k in 0..5) {
            val l = NativeCanvas.nLayerCreate(100, 64)
            val r = NativeCanvas.nRenderStroke(l, spec(k, width = 12f), line, 2, false)
            assertTrue("kind $k", r[2] > r[0])
            NativeCanvas.nLayerDestroy(l)
        }
    }

    @Test fun badInputIsSafe() {
        val l = NativeCanvas.nLayerCreate(10, 10)
        assertEquals(0, NativeCanvas.nRenderStroke(l, FloatArray(3), line, 2, false).let { it[2] - it[0] })
        assertEquals(0, NativeCanvas.nRenderStroke(999L, spec(0), line, 2, false).let { it[2] - it[0] })
        NativeCanvas.nLayerDestroy(l)
    }
}
