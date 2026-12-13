package com.animationstudio.domain

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Test

class ProjectFramesTest {
    private val s1 = BrushStroke(listOf(Point(0f, 0f), Point(1f, 1f)), 0xFF000000.toInt(), 4f)
    private val s2 = BrushStroke(listOf(Point(5f, 5f)), 0xFFFF0000.toInt(), 6f)
    private val s3 = BrushStroke(listOf(Point(9f, 2f), Point(3f, 7f)), 0xFF00FF00.toInt(), 5f)

    private fun threeFrames() = Project.initial().addFrameAfterCurrent().addFrameAfterCurrent()

    @Test fun insertBlankLeftAndRightOfAFrame() {
        val p = threeFrames()
        val before = p.frameIds
        val left = p.insertFrameAt(1)
        assertEquals(4, left.frameCount)
        assertEquals(1, left.currentFrame)
        assertEquals(before[0], left.frameIds[0])
        assertEquals(before[1], left.frameIds[2])
        val right = p.insertFrameAt(3)
        assertEquals(3, right.currentFrame)
        assertEquals(before, right.frameIds.take(3))
    }

    @Test fun insertAtStartAndOutOfRangeIsClamped() {
        val p = threeFrames()
        assertEquals(0, p.insertFrameAt(0).currentFrame)
        assertEquals(3, p.insertFrameAt(99).currentFrame)
        assertEquals(0, p.insertFrameAt(-5).currentFrame)
    }

    @Test fun pasteCopiesDrawingLayerIndependently() {
        val dl = Project.initial().layers[1].id
        var p = Project.initial().addStroke(dl, s1)
        val clip = p.frameClip(0)
        p = p.insertFrameAt(1, clip)
        assertEquals(listOf(s1), p.strokesAt(dl, 1))
        p = p.addStroke(dl, s2)
        assertEquals(listOf(s1, s2), p.strokesAt(dl, 1))
        assertEquals(listOf(s1), p.strokesAt(dl, 0))
    }

    @Test fun clipIgnoresSceneryAndInsertedFramesInheritIt() {
        val init = Project.initial()
        val sc = init.layers[0].id
        val p = init.addStroke(sc, s1)
        assertFalse(sc in p.frameClip(0))
        assertEquals(listOf(s1), p.insertFrameAt(1).strokesAt(sc, 1))
        assertEquals(listOf(s1), p.insertFrameAt(0).strokesAt(sc, 0))
    }

    @Test fun layerRangeCopiesOnlyThatLayerAndExtendsTheTimeline() {
        val init = Project.initial()
        val dl = init.layers[1].id
        val other = init.addLayer(LayerKind.DRAWING).layers.last().id
        // 3 frames; camada dl com s1,s2,s3; a outra camada tem um traço s2 só no frame 0
        var p = init.addLayer(LayerKind.DRAWING).addStroke(dl, s1).addStroke(other, s2)
        p = p.addFrameAfterCurrent().addStroke(dl, s2).addFrameAfterCurrent().addStroke(dl, s3)
        assertEquals(3, p.frameCount)
        val clips = p.layerClip(dl, 0..2)
        assertEquals(listOf(listOf(s1), listOf(s2), listOf(s3)), clips)
        // cola a seguir ao último: 3 + 3 = 6 frames; originais ficam; a outra camada não ganha nada
        val ids = p.frameIds
        val q = p.pasteLayerClip(dl, 3, clips)
        assertEquals(6, q.frameCount)
        assertEquals(ids, q.frameIds.take(3))
        assertEquals(listOf(s1, s2, s3, s1, s2, s3).map { listOf(it) }, (0..5).map { q.strokesAt(dl, it) })
        assertEquals(listOf(s2), q.strokesAt(other, 0))
        assertEquals(emptyList<BrushStroke>(), q.strokesAt(other, 4))
        assertEquals(3, q.currentFrame)
        // colar por cima substitui só essa camada e não empurra nada
        val r = q.pasteLayerClip(dl, 1, listOf(listOf(s3), listOf(s1)))
        assertEquals(6, r.frameCount)
        assertEquals(listOf(s1, s3, s1, s1, s2, s3).map { listOf(it) }, (0..5).map { r.strokesAt(dl, it) })
        // sem nada copiado não muda
        assertEquals(q, q.pasteLayerClip(dl, 0, emptyList()))
    }
}
