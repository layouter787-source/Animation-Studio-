package com.animationstudio.domain

import java.io.ByteArrayOutputStream
import java.util.zip.CRC32
import java.util.zip.Deflater
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class NativeImageTest {
    private fun chunk(out: ByteArrayOutputStream, type: String, data: ByteArray) {
        fun be(v: Int) = byteArrayOf((v ushr 24).toByte(), (v ushr 16).toByte(), (v ushr 8).toByte(), v.toByte())
        out.write(be(data.size))
        val body = type.toByteArray(Charsets.US_ASCII) + data
        out.write(body)
        val crc = CRC32().also { it.update(body) }
        out.write(be(crc.value.toInt()))
    }

    /** PNG RGBA 8 bits de uma só cor, escrito à mão (o android.jar dos testes não tem java.awt). */
    private fun png(w: Int, h: Int, argb: Int): ByteArray {
        val a = (argb ushr 24).toByte(); val r = (argb shr 16).toByte(); val g = (argb shr 8).toByte(); val b = argb.toByte()
        val raw = ByteArrayOutputStream()
        for (y in 0 until h) {
            raw.write(0)  // filtro nenhum
            for (x in 0 until w) { raw.write(r.toInt()); raw.write(g.toInt()); raw.write(b.toInt()); raw.write(a.toInt()) }
        }
        val def = Deflater()
        def.setInput(raw.toByteArray()); def.finish()
        val z = ByteArrayOutputStream()
        val buf = ByteArray(1024)
        while (!def.finished()) z.write(buf, 0, def.deflate(buf))
        def.end()
        val ihdr = ByteArrayOutputStream().apply {
            for (v in intArrayOf(w, h)) { write(v ushr 24); write(v ushr 16); write(v ushr 8); write(v) }
            write(8); write(6); write(0); write(0); write(0)
        }
        val out = ByteArrayOutputStream()
        out.write(byteArrayOf(137.toByte(), 80, 78, 71, 13, 10, 26, 10))
        chunk(out, "IHDR", ihdr.toByteArray())
        chunk(out, "IDAT", z.toByteArray())
        chunk(out, "IEND", ByteArray(0))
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
