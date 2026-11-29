package com.animationstudio.domain

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotSame
import org.junit.Assert.assertSame
import org.junit.Assert.assertTrue
import org.junit.Test

/** Prova a ponte Kotlin -> JNI -> C++ do núcleo do projeto e o registo de traços (a lógica em si é testada em C++). */
class NativeStudioTest {
    private fun stroke(x: Float) = BrushStroke(listOf(Point(x, x)), 0xFF000000.toInt(), 4f)

    @Test fun editsReturnNewProjectsAndKeepTheOldOneIntact() {
        val p = Project.initial()
        val s = stroke(1f)
        val q = p.addStroke(2L, s)
        assertEquals(0, p.strokesAt(2L, 0).size)
        assertEquals(1, q.strokesAt(2L, 0).size)
        assertSame(s, q.strokesAt(2L, 0)[0])
    }

    @Test fun noOpEditsReturnTheSameInstance() {
        val p = Project.initial()
        assertSame(p, p.addStroke(999L, stroke(1f)))
        assertSame(p, p.deleteCurrentFrame())
        assertSame(p, p.renameLayer(2L, "  "))
        assertSame(p, p.extendHold(0, 0))
        assertSame(p, p.shrinkHold(0, 3))
    }

    @Test fun unchangedDrawingsKeepTheSameStrokeListAcrossEdits() {
        // A cache de imagens por camada compara a lista de traços por identidade: tem de se manter.
        val a = Project.initial().addStroke(2L, stroke(1f))
        val listBefore = a.layers.first { it.id == 2L }.drawingAt(0L)!!.strokes
        val b = a.addLayer(LayerKind.DRAWING).setLayerOpacity(2L, 50)
        val listAfter = b.layers.first { it.id == 2L }.drawingAt(0L)!!.strokes
        assertSame(listBefore, listAfter)
        val c = b.addStroke(2L, stroke(2f))
        val changed = c.layers.first { it.id == 2L }.drawingAt(0L)!!.strokes
        assertNotSame(listBefore, changed)
        assertSame(listBefore[0], changed[0])
    }

    @Test fun releasedStrokesAreDroppedFromTheRegistry() {
        val before = StrokeRegistry.sizes()
        var p: Project? = Project.initial()
        for (i in 0 until 20) p = p!!.addStroke(2L, stroke(i.toFloat()))
        assertTrue(StrokeRegistry.sizes().first >= before.first + 20)
        p!!.layers  // materializa
        p = null
        // Sem referências, o finalizador liberta os handles; o registo esvazia na chamada seguinte.
        for (i in 0 until 20) {
            System.gc()
            System.runFinalization()
            StrokeRegistry.drain()
        }
        assertTrue("traços ainda registados: ${StrokeRegistry.sizes()}", StrokeRegistry.sizes().first <= before.first + 2)
    }

    @Test fun framesAndHoldWorkThroughTheBridge() {
        val s = stroke(1f)
        val withStroke = Project.initial().addStroke(2L, s)
        val held = withStroke.extendHold(0, 2)
        assertEquals(3, held.frameCount)
        assertEquals(2, held.holdEnd(0))
        assertTrue(held.sameExposure(0, 1))
        val next = withStroke.addFrameAfterCurrent()
        assertEquals(2, next.frameCount)
        assertEquals(1, next.currentFrame)
    }

    @Test fun playbackStepsAndRebuildFromParts() {
        assertEquals(0, NativeStudio.nNextPlaybackStep(2, 3, 1, 1)[0])
        assertEquals(1, NativeStudio.nNextPlaybackStep(2, 3, 0, 1)[2])
        val src = Project.initial().addStroke(2L, stroke(3f)).addFrameAfterCurrent()
        val copy = Project(src.frameIds, src.layers, src.currentFrame, src.nextId)
        assertEquals(src, copy)
        assertEquals(src.hashCode(), copy.hashCode())
        assertTrue(src != src.addFrameAfterCurrent())
        assertEquals(src.frameIds, copy.frameIds)
        assertEquals(src.nextId, copy.nextId)
        assertEquals(src.layers.map { it.name }, copy.layers.map { it.name })
        assertSame(src.strokesAt(2L, 0)[0], copy.strokesAt(2L, 0)[0])
    }

    @Test fun bucketDoesNotLeakThroughAHairlineAndFillsUnderTheLine() {
        // Folha 60x40 transparente com uma linha vertical muito leve (alfa 3/255) na coluna 30.
        val w = 60
        val h = 40
        val img = IntArray(w * h)
        for (y in 0 until h) img[y * w + 30] = (3 shl 24)
        val m = NativeStudio.nComputeFill(img, w, h, 10, 20, 0, 8, 0, 24)!!
        assertEquals(1, m[20 * w + 10].toInt())
        assertEquals(1, m[20 * w + 30].toInt())   // debaixo da linha também há cor (sem vão)
        assertEquals(0, m[20 * w + 50].toInt())   // do outro lado não passa
    }

    @Test fun dabRasterDrawsAHardLineAndKeepsTheCostBounded() {
        // 40 toques duros de 12 px ao longo de uma reta: opacidade cheia no meio, vazia fora.
        val n = 40
        val dabs = FloatArray(n * 5)
        for (i in 0 until n) {
            dabs[5 * i] = 10f + 4f * i; dabs[5 * i + 1] = 30f; dabs[5 * i + 2] = 12f; dabs[5 * i + 3] = 0f; dabs[5 * i + 4] = 1f
        }
        val plan = FloatArray(5)
        assertTrue(NativeStudio.nDabPlan(dabs, n, false, plan))
        val w = plan[2].toInt()
        val h = plan[3].toInt()
        val out = IntArray(w * h)
        NativeStudio.nDabRender(dabs, n, plan, 0, 1f, 1f, 0f, 0, 0f, null, out)
        val midX = ((60f - plan[0]) * plan[4]).toInt()
        val midY = ((30f - plan[1]) * plan[4]).toInt()
        assertEquals(255, out[midY * w + midX] ushr 24)
        assertEquals(0, out[0] ushr 24)
        // Um pincel enorme: a resolução desce e a imagem não passa do limite.
        val big = floatArrayOf(0f, 0f, 900f, 0f, 1f, 8000f, 6000f, 900f, 0f, 1f)
        assertTrue(NativeStudio.nDabPlan(big, 2, true, plan))
        assertTrue(plan[4] < 1f)
        assertTrue(plan[2] <= 2401f && plan[3] <= 2401f)
        assertTrue(!NativeStudio.nDabPlan(FloatArray(0), 0, false, plan))
    }

    @Test fun brushGenerationRunsInCppAndIsDeterministic() {
        val pts = List(40) { Point(10f + it * 5f, 50f + 8f * Math.sin(it / 4.0).toFloat()) }
        val a = StampGeometry.penDabs(pts, 8f, 0.07f, 3f, 0.25f, 0.05f, 7)
        val b = StampGeometry.penDabs(pts, 8f, 0.07f, 3f, 0.25f, 0.05f, 7)
        assertTrue(a.size > 100 && a.size <= StampGeometry.MAX_STAMPS)
        assertEquals(a.size, b.size)
        for (i in a.indices) { assertEquals(a[i].x, b[i].x, 0f); assertEquals(a[i].alpha, b[i].alpha, 0f) }
        assertTrue(a.first().alpha < 0.5f)                 // começa esbatido
        val soft = StampGeometry.dabs(pts, 10f, 0.4f, 0.08f)
        assertTrue(soft.first().size < 10f && soft[soft.size / 2].size == 10f)
        val pl = StrokeGeometry.parallel(pts, 20f, 3)
        assertEquals(3, pl.lines.size)
        assertTrue(Math.abs(pl.lines[0][5].y - pl.lines[2][5].y) > 5f)
    }
}
