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
}
