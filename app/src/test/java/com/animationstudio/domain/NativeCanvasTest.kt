package com.animationstudio.domain

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

/** Prova a ponte JNI do motor do canvas (a lógica é testada em C++ em studio_canvas_test.cpp e studio_session_test.cpp). */
class NativeCanvasTest {
    private val brush = floatArrayOf(10f, 1f, 1f, 0.07f, 0f, 255f, 0f, 0f, 0f, 0.2f, 0.3f, 1f, 1f, 90f, 1.2f, 9f, 0f, 0f, 0f, 1f)
    private val view = floatArrayOf(1f, 0f, 0f, 0f)

    @Test fun strokeUndoRedo() {
        val layer = NativeCanvas.nLayerCreate(200, 100)
        val session = NativeCanvas.nSessionCreate()
        assertTrue(layer > 0 && session > 0)
        NativeCanvas.nStrokeBegin(session, layer, view, brush, 20f, 50f, 1f, 0f)
        for (i in 1..30) NativeCanvas.nStrokeMove(session, 20f + 5f * i, 50f, 1f, i * 8f)
        val r = NativeCanvas.nStrokeEnd(session, 170f, 50f, 1f)
        assertTrue(r[2] > r[0])
        val px = IntArray(1)
        NativeCanvas.nCopyRect(layer, 100, 50, 101, 51, px)
        assertEquals(255, px[0] ushr 24)
        assertEquals(255, (px[0] shr 16) and 255)
        val u = NativeCanvas.nUndo(layer)
        assertTrue(u[2] > u[0])
        NativeCanvas.nCopyRect(layer, 100, 50, 101, 51, px)
        assertEquals(0, px[0] ushr 24)
        NativeCanvas.nRedo(layer)
        NativeCanvas.nCopyRect(layer, 100, 50, 101, 51, px)
        assertEquals(255, px[0] ushr 24)
        NativeCanvas.nSessionDestroy(session)
        NativeCanvas.nLayerDestroy(layer)
    }
}
