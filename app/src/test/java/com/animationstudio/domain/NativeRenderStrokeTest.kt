package com.animationstudio.domain

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class NativeRenderStrokeTest {
    private val line = floatArrayOf(10f, 32f, 1f, 0f, 90f, 32f, 1f, 50f)

    private fun paint(layer: Long, brush: String = "", argb: Int = 0xFFFFFFFF.toInt(), width: Float = 10f, erase: Boolean = false, mode: Int = 0, hard: Float = 1f, undo: Boolean = false) =
        NativeCanvas.nRenderBrush(layer, brush, argb, width, 0f, hard, erase, mode, true, false, line, 2, undo)

    private fun alphaAt(layer: Long, x: Int, y: Int): Int {
        val px = IntArray(1)
        NativeCanvas.nCopyRect(layer, x, y, x + 1, y + 1, px)
        return px[0] ushr 24
    }

    @Test fun solidStrokeIsPaintedAndUndoable() {
        val l = NativeCanvas.nLayerCreate(100, 64)
        val r = paint(l, undo = true)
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
        paint(l, argb = 0x80FFFFFF.toInt())
        val a = alphaAt(l, 50, 32)
        assertTrue("alpha $a", a in 120..135)
        paint(l, erase = true, width = 20f)
        assertEquals(0, alphaAt(l, 50, 32))
        NativeCanvas.nLayerDestroy(l)
    }

    @Test fun softEdgeOilPencilAndLinesBrushesPaint() {
        for ((id, hard) in listOf("" to 0.5f, "oil" to 1f, "pencil_hb" to 1f, "airbrush" to 1f)) {
            val l = NativeCanvas.nLayerCreate(100, 64)
            val r = paint(l, brush = id, width = 12f, hard = hard)
            if (id != "airbrush") assertTrue("brush '$id'", r[2] > r[0])
            NativeCanvas.nLayerDestroy(l)
        }
        for (p in BrushLibrary.all.filter { it.proc < 0 }) {
            val l = NativeCanvas.nLayerCreate(100, 64)
            val r = paint(l, brush = p.id, width = 12f)
            assertTrue("brush ${p.id} painted nothing", r[2] > r[0])
            NativeCanvas.nLayerDestroy(l)
        }
    }

    @Test fun badInputIsSafe() {
        val l = NativeCanvas.nLayerCreate(10, 10)
        assertEquals(0, NativeCanvas.nRenderBrush(l, "", -1, 5f, 0f, 1f, false, 0, true, false, FloatArray(2), 2, false).let { it[2] - it[0] })
        assertEquals(0, paint(999L).let { it[2] - it[0] })
        NativeCanvas.nLayerDestroy(l)
    }

    @Test fun downscaleAveragesAndKeepsStraightColor() {
        val l = NativeCanvas.nLayerCreate(100, 64)
        paint(l)
        val d = NativeCanvas.nDownscale(l, 50, 32, 0, 0, 100, 64)
        assertEquals(listOf(0, 0, 50, 32), d.take(4))
        val at = { x: Int, y: Int -> d[4 + y * 50 + x] }
        assertEquals(255, at(25, 16) ushr 24)
        assertEquals(255, (at(25, 16) shr 16) and 255)   // cor reta (branca), não premultiplicada
        assertEquals(0, at(25, 2) ushr 24)
        NativeCanvas.nLayerDestroy(l)
    }

    @Test fun downscaleOfADirtyRectMatchesTheFullImage() {
        val l = NativeCanvas.nLayerCreate(100, 64)
        paint(l)
        val full = NativeCanvas.nDownscale(l, 50, 32, 0, 0, 100, 64)
        val part = NativeCanvas.nDownscale(l, 50, 32, 40, 20, 60, 44)
        val x0 = part[0]; val y0 = part[1]; val w = part[2] - x0; val h = part[3] - y0
        assertTrue(w > 0 && h > 0 && w < 50 && h < 32)
        for (y in 0 until h) for (x in 0 until w) assertEquals(full[4 + (y0 + y) * 50 + (x0 + x)], part[4 + y * w + x])
        NativeCanvas.nLayerDestroy(l)
    }

    @Test fun downscaleRefusesEnlargingAndEmpty() {
        val l = NativeCanvas.nLayerCreate(100, 64)
        assertEquals(4, NativeCanvas.nDownscale(l, 200, 128, 0, 0, 100, 64).size)
        assertEquals(4, NativeCanvas.nDownscale(l, 50, 32, 10, 10, 10, 20).size)
        assertEquals(4, NativeCanvas.nDownscale(999L, 50, 32, 0, 0, 100, 64).size)
        NativeCanvas.nLayerDestroy(l)
    }
}
