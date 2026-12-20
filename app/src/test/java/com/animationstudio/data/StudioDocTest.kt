package com.animationstudio.data

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File

/** O projeto aberto como o editor o vai usar: camadas independentes, histórico, imagem e gravação. */
class StudioDocTest {
    private fun tmp() = File.createTempFile("studiodoc", ".anp").also { it.delete(); it.deleteOnExit() }
    private fun line(x: Float) = StudioDoc.StrokeIn(0xFF112233.toInt(), 12f, 0.6f, 1f, false, 0, "", floatArrayOf(x, 20f, x + 30f, 20f))

    @Test fun layersFramesAndHistory() {
        val d = StudioDoc.open(tmp(), true)!!
        val r0 = d.revision
        d.addLayer(0, "Fundo")
        d.addLayer(1, "Personagem")
        assertTrue(d.revision > r0)
        repeat(3) { d.insertFrame(1, d.scene().layers[1].frames.size) }
        val s = d.scene()
        assertEquals(2, s.layers.size)
        assertEquals(1, s.layers[0].frames.size)
        assertEquals(4, s.layers[1].frames.size)
        assertEquals(4, s.length)
        assertEquals(4, s.layers[1].cels.size)
        assertTrue("a vista não muda sem edição", s === d.scene())

        assertTrue(d.canUndo())
        assertTrue(d.undo())
        assertEquals(3, d.scene().layers[1].frames.size)
        assertTrue(d.canRedo())
        assertTrue(d.redo())
        assertEquals(4, d.scene().layers[1].frames.size)
        d.close()
        assertFalse(d.isOpen)
        assertEquals(0, d.scene().layers.size)
    }

    @Test fun drawRenderThumbAndSave() {
        val f = tmp()
        val d = StudioDoc.open(f, true)!!
        d.addLayer(0, "Desenho")
        val dr = d.drawingAt(0, 0)
        assertTrue(dr > 0)
        val w = 100
        val h = 60
        val out = IntArray(w * h)
        assertTrue(d.render(0, w, h, out))
        assertEquals(0xFFFFFFFF.toInt(), out[20 * w + 30])
        assertTrue(d.addStroke(dr, line(10f)))
        assertTrue(d.render(0, w, h, out))
        assertTrue(out[20 * w + 30] != 0xFFFFFFFF.toInt())
        val t = d.thumb(0, w, h, 50, 50)!!
        assertEquals(50, t[0]); assertEquals(30, t[1]); assertEquals(2 + 50 * 30, t.size)

        d.group { d.addStroke(dr, line(10f)); d.addStroke(dr, line(40f)) }
        assertEquals(3, d.strokeCount(dr))
        assertTrue(d.undo())
        assertEquals("o grupo desfaz-se de uma vez", 1, d.strokeCount(dr))
        d.redo()
        assertTrue(d.save())
        d.close()

        val e = StudioDoc.open(f, false)!!
        assertEquals(3, e.strokeCount(e.drawingAt(0, 0)))
        assertFalse("o histórico não vai no ficheiro", e.canUndo())
        e.close()
    }

    @Test fun layerPropsAndTail() {
        val d = StudioDoc.open(tmp(), true)!!
        d.addLayer(0, "A")
        assertTrue(d.setLayer(0, name = "Nova", opacity = 40, visible = 0, tail = NativeEdit.TAIL_LOOP))
        val l = d.scene().layers[0]
        assertEquals("Nova", l.name); assertEquals(40, l.opacity); assertFalse(l.visible); assertEquals(NativeEdit.TAIL_LOOP, l.tail)
        assertNotNull(d.meta())
        d.close()
    }

    @Test fun wholeStrokeEraser() {
        val d = StudioDoc.open(tmp(), true)!!
        d.addLayer(0, "Desenho")
        val dr = d.drawingAt(0, 0)
        d.addStroke(dr, line(10f))
        d.addStroke(dr, StudioDoc.StrokeIn(0xFF000000.toInt(), 6f, 0f, 1f, false, 0, "", floatArrayOf(10f, 60f, 90f, 60f)))
        assertEquals(2, d.strokeCount(dr))
        assertEquals("longe de tudo", 0, d.eraseWhole(dr, floatArrayOf(50f, 90f), 2f))
        val rev = d.revision
        assertEquals(1, d.eraseWhole(dr, floatArrayOf(50f, 55f, 50f, 65f), 2f))
        assertTrue(d.revision > rev)
        assertEquals(1, d.strokeCount(dr))
        assertTrue(d.undo())
        assertEquals(2, d.strokeCount(dr))
        d.close()
    }
}
