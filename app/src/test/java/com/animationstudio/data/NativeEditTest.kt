package com.animationstudio.data

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File

/** O editor com histórico no motor C++, usado como a interface o vai usar: abrir, editar, desfazer, compor, gravar, reabrir. */
class NativeEditTest {
    private fun tmp() = File.createTempFile("edit", ".anp").also { it.delete(); it.deleteOnExit() }

    private fun stroke(h: Long, drawing: Long, x: Float): Boolean =
        NativeEdit.nAddStroke(h, drawing, 0xFF112233.toInt(), 12f, 0.6f, 1f, false, 0, "", floatArrayOf(x, 20f, x + 30f, 20f), null, null, null, null, null)

    @Test fun layersAreIndependentAndUndoable() {
        val f = tmp()
        val h = NativeDoc.nOpen(f.path, true)
        assertTrue(h != 0L)
        NativeEdit.nAddLayer(h, 0, "Camada 1", 0)
        repeat(3) { NativeEdit.nInsertFrame(h, 0, NativeDoc.nLayerFrames(h, 0).size) }
        assertEquals(4, NativeDoc.nLayerFrames(h, 0).size)
        NativeEdit.nAddLayer(h, 1, "Camada 2", 0)
        assertEquals(1, NativeDoc.nLayerFrames(h, 1).size)
        assertTrue(NativeEdit.nInsertFrame(h, 1, 1) > 0)
        assertEquals(2, NativeDoc.nLayerFrames(h, 1).size)
        assertEquals(4, NativeDoc.nLayerFrames(h, 0).size)
        assertEquals(4L, NativeDoc.nScene(h)[3])

        assertTrue(NativeEdit.nUndo(h))
        assertEquals(1, NativeDoc.nLayerFrames(h, 1).size)
        assertTrue(NativeEdit.nRedo(h))
        assertEquals(2, NativeDoc.nLayerFrames(h, 1).size)
        NativeDoc.nClose(h)
    }

    @Test fun strokesRenderUndoAndSurviveSaving() {
        val f = tmp()
        val h = NativeDoc.nOpen(f.path, true)
        NativeEdit.nAddLayer(h, 0, "Desenho", 0)
        val d = NativeDoc.nLayerFrames(h, 0)[0]
        NativeEdit.nClearHistory(h)
        val w = 100
        val ht = 60
        val out = IntArray(w * ht)
        assertTrue(NativeDoc.nRenderFrame(h, 0, w, ht, out))
        assertEquals(0xFFFFFFFF.toInt(), out[20 * w + 30])  // folha branca

        assertTrue(stroke(h, d, 10f))
        assertTrue(NativeDoc.nRenderFrame(h, 0, w, ht, out))
        assertTrue("o traço aparece", out[20 * w + 30] != 0xFFFFFFFF.toInt())

        assertTrue(NativeEdit.nUndo(h))
        assertTrue(NativeDoc.nRenderFrame(h, 0, w, ht, out))
        assertEquals("o desfazer repinta", 0xFFFFFFFF.toInt(), out[20 * w + 30])
        assertEquals(0L, NativeEdit.nHistory(h)[0])
        assertEquals(1L, NativeEdit.nHistory(h)[1])
        assertTrue(NativeEdit.nRedo(h))
        assertEquals(1, NativeDoc.nDrawingStrokes(h, d))

        NativeEdit.nBeginGroup(h)
        stroke(h, d, 5f); stroke(h, d, 6f)
        NativeEdit.nEndGroup(h)
        assertEquals(3, NativeDoc.nDrawingStrokes(h, d))
        assertTrue(NativeEdit.nUndo(h))
        assertEquals(1, NativeDoc.nDrawingStrokes(h, d))
        assertTrue(NativeEdit.nRedo(h))

        assertEquals(1L, NativeDoc.nCommit(h)[0])
        NativeDoc.nClose(h)
        val h2 = NativeDoc.nOpen(f.path, false)
        assertTrue(h2 != 0L)
        assertEquals(3, NativeDoc.nDrawingStrokes(h2, NativeDoc.nLayerFrames(h2, 0)[0]))
        assertFalse(NativeEdit.nHistory(h2)[0] > 0)  // o histórico não é gravado
        NativeDoc.nClose(h2)
    }

    @Test fun layerPropertiesAndTail() {
        val f = tmp()
        val h = NativeDoc.nOpen(f.path, true)
        NativeEdit.nAddLayer(h, 0, "A", 0)
        assertTrue(NativeEdit.nSetLayerProps(h, 0, "Fundo", 50, 0, NativeEdit.TAIL_LOOP))
        assertEquals("Fundo", NativeDoc.nLayerName(h, 0))
        val l = NativeDoc.nLayer(h, 0)
        assertEquals(50L, l[2]); assertEquals(0L, l[3]); assertEquals(2L, l[4])
        assertTrue(NativeEdit.nUndo(h))
        assertEquals("A", NativeDoc.nLayerName(h, 0))
        assertEquals(100L, NativeDoc.nLayer(h, 0)[2])
        assertFalse(NativeEdit.nRemoveLayer(h, 0))  // a última camada fica
        assertFalse(NativeEdit.nInsertFrame(h, 7, 0) > 0)
        NativeDoc.nClose(h)
    }

    @Test fun thumbnailsFitAndShareTheCache() {
        val f = tmp()
        val h = NativeDoc.nOpen(f.path, true)
        NativeEdit.nAddLayer(h, 0, "A", 0)
        val d = NativeDoc.nLayerFrames(h, 0)[0]
        val t0 = NativeDoc.nThumbFrame(h, 0, 400, 200, 100, 100)!!
        assertEquals(100, t0[0]); assertEquals(50, t0[1]); assertEquals(2 + 100 * 50, t0.size)
        assertEquals(0xFFFFFFFF.toInt(), t0[2])
        stroke(h, d, 0f)  // traço grosso a atravessar a folha
        val t1 = NativeDoc.nThumbFrame(h, 0, 400, 200, 100, 100)!!
        assertTrue("a miniatura acompanha a edição", t1.drop(2).any { it != 0xFFFFFFFF.toInt() })
        assertEquals(null, NativeDoc.nThumbFrame(12345, 0, 400, 200, 100, 100))
        NativeDoc.nClose(h)
    }

    /** Poligonal densa (de 2 em 2 píxeis), como as amostras do toque. */
    private fun dense(vararg p: Float): FloatArray {
        val out = ArrayList<Float>()
        var i = 0
        while (i + 3 < p.size) {
            val dx = p[i + 2] - p[i]; val dy = p[i + 3] - p[i + 1]
            val n = maxOf(1, (Math.sqrt((dx * dx + dy * dy).toDouble()) / 2).toInt())
            for (k in 0 until n) { out.add(p[i] + dx * k / n); out.add(p[i + 1] + dy * k / n) }
            i += 2
        }
        out.add(p[p.size - 2]); out.add(p[p.size - 1])
        return out.toFloatArray()
    }

    private fun ink(h: Long, d: Long, mode: Int, xy: FloatArray) =
        NativeEdit.nAddStroke(h, d, 0xFF000000.toInt(), 4f, 0f, 1f, false, mode, "", xy, null, null, null, null, null)

    @Test fun bucketFillsDragsAndClosesGaps() {
        val f = tmp()
        val h = NativeDoc.nOpen(f.path, true)
        NativeEdit.nAddLayer(h, 0, "A", 0)
        val d = NativeDoc.nLayerFrames(h, 0)[0]
        assertTrue(ink(h, d, 0, dense(10f, 10f, 90f, 10f, 90f, 110f, 10f, 110f, 10f, 10f)))
        assertTrue(ink(h, d, 0, dense(110f, 10f, 190f, 10f, 190f, 110f, 110f, 110f, 110f, 10f)))
        val w = 200; val ht = 120
        val out = IntArray(w * ht)
        assertTrue(NativeEdit.nBucket(h, d, w, ht, 50, 60, 0xFFFF0000.toInt(), -1, -1, -1))
        assertTrue(NativeDoc.nRenderFrame(h, 0, w, ht, out))
        assertEquals(0xFFFF0000.toInt(), out[60 * w + 50])
        assertEquals(0xFFFFFFFF.toInt(), out[60 * w + 150])
        assertTrue(NativeEdit.nUndo(h))
        assertTrue(NativeDoc.nRenderFrame(h, 0, w, ht, out))
        assertEquals(0xFFFFFFFF.toInt(), out[60 * w + 50])
        assertFalse(NativeEdit.nBucket(h, d, w, ht, 5000, 5000, 0, -1, -1, -1))

        val before = NativeEdit.nHistory(h)[0]
        assertEquals(3, NativeEdit.nBucketDrag(h, d, w, ht, floatArrayOf(50f, 60f, 100f, 60f, 150f, 60f), 0xFF0000FF.toInt(), -1, -1, -1))
        assertEquals(before + 1, NativeEdit.nHistory(h)[0])
        assertTrue(NativeEdit.nUndo(h))

        // fresta grande: com uma linha de fecho (invisível) o balde já não vaza
        val d2 = NativeEdit.nInsertFrame(h, 0, 1)
        assertTrue(ink(h, d2, 0, dense(10f, 10f, 90f, 10f, 90f, 110f, 10f, 110f, 10f, 70f)))
        assertTrue(ink(h, d2, NativeEdit.MODE_GAP_CLOSER, dense(10f, 70f, 10f, 10f)))
        assertTrue(NativeEdit.nBucket(h, d2, w, ht, 50, 60, 0xFF00AA00.toInt(), -1, -1, -1))
        assertTrue(NativeDoc.nRenderFrame(h, 1, w, ht, out))
        assertEquals(0xFF00AA00.toInt(), out[60 * w + 50])
        assertEquals(0xFFFFFFFF.toInt(), out[60 * w + 5])
        assertEquals(0xFFFFFFFF.toInt(), out[40 * w + 5])   // fora da linha de fecho: nada vazou
        assertTrue(out[40 * w + 10] != 0xFF000000.toInt())    // a linha de fecho não se vê (nem a negro)
        NativeDoc.nClose(h)
    }

    @Test fun lassoSelectsMovesAndFills() {
        val f = tmp()
        val h = NativeDoc.nOpen(f.path, true)
        NativeEdit.nAddLayer(h, 0, "A", 0)
        val d = NativeDoc.nLayerFrames(h, 0)[0]
        assertTrue(ink(h, d, 0, dense(20f, 20f, 60f, 20f)))
        assertTrue(ink(h, d, 0, dense(20f, 80f, 60f, 80f)))
        val sel = NativeEdit.nLassoSelect(h, d, floatArrayOf(5f, 5f, 80f, 5f, 80f, 50f, 5f, 50f))
        assertEquals(1, sel.size); assertEquals(0, sel[0])
        val b = NativeEdit.nStrokeBounds(h, d, sel)!!
        assertEquals(18f, b[0], 0.5f)
        val w = 200; val ht = 120
        val out = IntArray(w * ht)
        assertTrue(NativeEdit.nTransformStrokes(h, d, sel, 1f, 0f, 0f, 1f, 100f, 30f))
        assertTrue(NativeDoc.nRenderFrame(h, 0, w, ht, out))
        assertEquals(0xFF000000.toInt(), out[50 * w + 140])
        assertEquals(0xFFFFFFFF.toInt(), out[20 * w + 40])
        assertTrue(NativeEdit.nUndo(h))
        assertTrue(NativeDoc.nRenderFrame(h, 0, w, ht, out))
        assertEquals(0xFF000000.toInt(), out[20 * w + 40])
        assertTrue(NativeEdit.nLassoFill(h, d, w, ht, floatArrayOf(100f, 70f, 180f, 70f, 140f, 110f), 0xFF2288FF.toInt()))
        assertTrue(NativeDoc.nRenderFrame(h, 0, w, ht, out))
        assertEquals(0xFF2288FF.toInt(), out[85 * w + 140])
        assertEquals(0, NativeEdit.nLassoSelect(h, d, floatArrayOf(0f, 0f, 1f, 1f)).size)
        NativeDoc.nClose(h)
    }
}
