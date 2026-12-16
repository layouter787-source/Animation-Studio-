package com.animationstudio.domain

import java.awt.image.BufferedImage
import java.io.ByteArrayOutputStream
import javax.imageio.ImageIO
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class NativeImageTest {
    private fun png(w: Int, h: Int, argb: Int): ByteArray {
        val im = BufferedImage(w, h, BufferedImage.TYPE_INT_ARGB)
        for (y in 0 until h) for (x in 0 until w) im.setRGB(x, y, argb)
        val out = ByteArrayOutputStream()
        ImageIO.write(im, "png", out)
        return out.toByteArray()
    }

    private fun px(layer: Long, x: Int, y: Int): Int {
        val a = IntArray(1)
        NativeCanvas.nCopyRect(layer, x, y, x + 1, y + 1, a)
        return a[0]
    }

    @Test fun decodesAndDrawsWithTransformAndUndo() {
        val img = NativeCanvas.nImageLoad(png(10, 8, 0xFFC86432.toInt()))
        assertTrue(img != 0L)
        assertEquals(listOf(10, 8), NativeCanvas.nImageSize(img).toList())
        val l = NativeCanvas.nLayerCreate(64, 64)
        val r = NativeCanvas.nImageDraw(l, img, floatArrayOf(2f, 0f, 0f, 2f, 10f, 20f), 1f, 0, false, 0, true)
        assertTrue(r[2] > r[0] && r[3] > r[1])
        assertEquals(0xFFC86432.toInt(), px(l, 20, 28))
        assertEquals(0, px(l, 5, 28) ushr 24)
        NativeCanvas.nUndo(l)
        assertEquals(0, px(l, 20, 28) ushr 24)
        NativeCanvas.nImageDraw(l, img, floatArrayOf(1f, 0f, 0f, 1f, 0f, 0f), 1f, 0, false, 0xFF0000FF.toInt(), false)
        assertEquals(0xFF0000FF.toInt(), px(l, 4, 4))
        NativeCanvas.nImageDestroy(img)
        NativeCanvas.nLayerDestroy(l)
    }

    @Test fun badInputIsSafe() {
        assertEquals(0L, NativeCanvas.nImageLoad(ByteArray(100)))
        assertEquals(0L, NativeCanvas.nImageLoad(ByteArray(3)))
        assertEquals(listOf(0, 0), NativeCanvas.nImageSize(12345L).toList())
        val l = NativeCanvas.nLayerCreate(8, 8)
        assertEquals(0, NativeCanvas.nImageDraw(l, 999L, FloatArray(6), 1f, 0, false, 0, false).let { it[2] - it[0] })
        NativeCanvas.nLayerDestroy(l)
    }
}
