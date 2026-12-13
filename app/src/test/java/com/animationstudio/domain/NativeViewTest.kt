package com.animationstudio.domain

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertTrue
import org.junit.Test

/** Prova a ponte JNI da vista (a lógica é testada em C++ em studio_view_test.cpp). */
class NativeViewTest {
    private val brush = floatArrayOf(40f, 1f, 1f, 0.07f, 0f, 255f, 0f, 0f, 0f, 0.2f, 0.3f, 1f, 1f, 90f, 1.2f, 9f, 0f, 0f, 0f, 1f)
    private val view = floatArrayOf(1f, 0f, 0f, 0f)

    @Test fun zoomShowsTheSameDrawingAtEveryScale() {
        val layer = NativeCanvas.nLayerCreate(256, 256)
        val session = NativeCanvas.nSessionCreate()
        NativeCanvas.nStrokeBegin(session, layer, view, brush, 128f, 128f, 1f, 0f)
        val r = NativeCanvas.nStrokeEnd(session, 128f, 128f, 1f)
        NativeView.nRefresh(layer, r[0], r[1], r[2], r[3])
        for (scale in floatArrayOf(0.25f, 0.5f, 1f, 2f)) {
            val w = (256 * scale).toInt()
            val px = NativeView.compose(longArrayOf(layer), floatArrayOf(1f), 0xFFFFFF, 0x282828, scale, 0f, 0f, w, w)
            assertNotNull(px)
            val c = px!![(w / 2) * w + w / 2]
            assertEquals(0xFF, (c shr 16) and 255)
            assertTrue(((c shr 8) and 255) < 8)
            assertEquals(0xFFFFFF, px[0] and 0xFFFFFF)
        }
        assertEquals(null, NativeView.compose(longArrayOf(), floatArrayOf(), 0, 0, 1f, 0f, 0f, 8, 8))
        NativeView.nDrop(layer)
        NativeCanvas.nSessionDestroy(session)
        NativeCanvas.nLayerDestroy(layer)
    }
}
