package com.animationstudio.domain

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class CameraTest {
    private val tol = 0.01f
    private val ids = listOf(10L, 20L, 30L, 40L)

    @Test fun interpolatesBetweenKeysByFrame() {
        val t = CameraTrack()
            .withKey(10L, CameraKey(100f, 100f, 1f, 0f))
            .withKey(40L, CameraKey(400f, 100f, 4f, 1.5f))
        val mid = CameraMath.at(ids, t, 1.5f, 800f, 600f)
        assertEquals(250f, mid.cx, tol)
        assertEquals(2f, mid.zoom, tol)
        assertEquals(0.75f, mid.rotation, tol)
        assertEquals(100f, CameraMath.at(ids, t, -5f, 800f, 600f).cx, tol)
        assertEquals(400f, CameraMath.at(ids, t, 9f, 800f, 600f).cx, tol)
        val none = CameraMath.at(ids, CameraTrack(), 2f, 800f, 600f)
        assertEquals(400f, none.cx, tol)
        assertEquals(300f, none.cy, tol)
    }

    @Test fun interpolationIsLinear() {
        val t = CameraTrack().withKey(10L, CameraKey(0f, 0f, 1f, 0f)).withKey(40L, CameraKey(300f, 0f, 1f, 0f))
        assertEquals(50f, CameraMath.at(ids, t, 0.5f, 800f, 600f).cx, tol)
        assertEquals(150f, CameraMath.at(ids, t, 1.5f, 800f, 600f).cx, tol)
    }

    @Test fun keyIsAnchoredToTheFrameNotTheIndex() {
        val t = CameraTrack().withKey(30L, CameraKey(50f, 50f, 2f, 0f))
        val afterInsert = listOf(10L, 99L, 20L, 30L, 40L)
        assertEquals(50f, CameraMath.at(afterInsert, t, 3f, 800f, 600f).cx, tol)
        assertEquals(50f, CameraMath.at(afterInsert, t, 0f, 800f, 600f).cx, tol)
        assertEquals(CameraTrack(), t.withoutKey(30L))
    }

    @Test fun affineCentersAndFramesTheView() {
        val k = CameraKey(120f, 80f, 2f, 0.5f)
        val a = k.outputAffine(400f, 300f)
        val c = a.map(Point(120f, 80f))
        assertEquals(200f, c.x, tol)
        assertEquals(150f, c.y, tol)
        val rect = k.rect(400f, 300f)
        assertEquals(4, rect.size)
        val corners = listOf(Point(0f, 0f), Point(400f, 0f), Point(400f, 300f), Point(0f, 300f))
        for (i in 0..3) {
            val o = a.map(rect[i])
            assertEquals(corners[i].x, o.x, 0.05f)
            assertEquals(corners[i].y, o.y, 0.05f)
        }
        val whole = CameraKey.default(400f, 300f).outputAffine(400f, 300f).map(Point(37f, 11f))
        assertEquals(37f, whole.x, tol)
        assertEquals(11f, whole.y, tol)
    }

    @Test fun easingChangesTheInBetweens() {
        val lin = CameraTrack().withKey(10L, CameraKey(0f, 0f, 1f, 0f)).withKey(40L, CameraKey(300f, 0f, 1f, 0f))
        val eIn = CameraTrack().withKey(10L, CameraKey(0f, 0f, 1f, 0f, ease = CameraEase.EASE_IN)).withKey(40L, CameraKey(300f, 0f, 1f, 0f))
        val hold = CameraTrack().withKey(10L, CameraKey(0f, 0f, 1f, 0f, ease = CameraEase.HOLD)).withKey(40L, CameraKey(300f, 0f, 1f, 0f))
        assertTrue(CameraMath.at(ids, eIn, 0.5f, 800f, 600f).cx < CameraMath.at(ids, lin, 0.5f, 800f, 600f).cx)
        assertEquals(0f, CameraMath.at(ids, hold, 2.9f, 800f, 600f).cx, tol)
        assertEquals(300f, CameraMath.at(ids, hold, 3f, 800f, 600f).cx, tol)
        assertEquals(0.5f, CameraEase.value(CameraEase.EASE_IN_OUT, 0.5f), 0.01f)
    }

    @Test fun turnsAddFullRotations() {
        val t = CameraTrack().withKey(10L, CameraKey(0f, 0f, 1f, 0f, turns = 1)).withKey(40L, CameraKey(0f, 0f, 1f, 0f))
        assertEquals(Math.PI.toFloat(), CameraMath.at(ids, t, 1.5f, 800f, 600f).rotation, 0.02f)
    }

    @Test fun shakeMovesTheCameraOnlyInsideItsRange() {
        val base = CameraTrack().withKey(10L, CameraKey(400f, 300f, 1f, 0f)).withKey(40L, CameraKey(400f, 300f, 1f, 0f))
        val t = CameraMath.cycleShake(ids, base, 10L)
        assertEquals(1, CameraMath.shakeLevel(t, 10L))
        var moved = false
        for (i in 0..30) {
            val k = CameraMath.at(ids, t, i / 10f, 800f, 600f)
            if (kotlin.math.abs(k.cx - 400f) > 0.05f || kotlin.math.abs(k.cy - 300f) > 0.05f) moved = true
        }
        assertTrue(moved)
        assertEquals(CameraMath.at(ids, t, 1.2f, 800f, 600f), CameraMath.at(ids, t, 1.2f, 800f, 600f))
        var off = t
        repeat(3) { off = CameraMath.cycleShake(ids, off, 10L) }
        assertEquals(0, CameraMath.shakeLevel(off, 10L))
    }

    @Test fun firstKeyAfterTheStartAlsoCreatesTheBaseKey() {
        val t = CameraMath.withKeyAtStart(ids, CameraTrack(), 30L, CameraKey(100f, 100f, 2f, 0f), 800f, 600f)
        assertEquals(setOf(10L, 30L), t.keys.keys)
        assertEquals(400f, t.keys.getValue(10L).cx, tol)
        val again = CameraMath.withKeyAtStart(ids, t, 40L, CameraKey(1f, 1f, 1f, 0f), 800f, 600f)
        assertEquals(setOf(10L, 30L, 40L), again.keys.keys)
    }

    @Test fun recordingIsSmoothedAndSimplified() {
        val many = (0..40).map { it.toLong() }
        var t = CameraTrack()
        for (i in 0..40) t = t.withKey(i.toLong(), CameraKey(i * 10f + (if (i % 2 == 0) 3f else -3f), 100f, 1f, 0f))
        val out = CameraMath.finishRecording(many, t, 0L, 40L, 3, 800f, 600f)
        assertTrue(out.keys.size < t.keys.size)
        assertTrue(out.keys.containsKey(0L) && out.keys.containsKey(40L))
        assertEquals(200f, CameraMath.at(many, out, 20f, 800f, 600f).cx, 6f)
    }

    @Test fun pathHasPointsBetweenKeys() {
        val t = CameraTrack().withKey(10L, CameraKey(0f, 0f, 1f, 0f)).withKey(40L, CameraKey(300f, 0f, 1f, 0f))
        assertTrue(CameraMath.pathPoints(ids, t, 8).isNotEmpty())
        assertEquals(0, CameraMath.pathPoints(ids, CameraTrack().withKey(10L, CameraKey(0f, 0f, 1f, 0f)), 8).size)
    }

    @Test fun channelsAreIndependentAndCycleRepeats() {
        // posição: chaves nos frames 10 e 40; zoom: chaves só nos frames 20 e 40.
        val t = CameraTrack()
            .withKey(10L, CameraKey(0f, 300f, 1f, 0f, channels = CameraChannel.POS))
            .withKey(20L, CameraKey(999f, 999f, 3f, 0f, channels = CameraChannel.ZOOM))
            .withKey(40L, CameraKey(300f, 300f, 1f, 0f, channels = CameraChannel.POS or CameraChannel.ZOOM))
        val mid = CameraMath.at(ids, t, 1f, 800f, 600f)  // frame 20 (índice 1)
        assertEquals(100f, mid.cx, 1f)  // posição ignora a chave do zoom
        assertEquals(3f, mid.zoom, tol)
        val flat = CameraMath.flatKeys(ids, t)
        assertEquals(3 * NativeCamera.KEY_STRIDE, flat.size)
        val cyc = CameraTrack()
            .withKey(10L, CameraKey(0f, 0f, 1f, 0f))
            .withKey(20L, CameraKey(100f, 0f, 1f, 0f, cycle = true))
        assertEquals(40f, CameraMath.at(ids, cyc, 1.4f, 800f, 600f).cx, 1f)
        assertEquals(50f, CameraMath.at(ids, cyc, 2.5f, 800f, 600f).cx, 1f)
    }

    @Test fun importImagesCreatesOneFrameEach() {
        val p0 = Project.initial()
        val dl = p0.layers[1].id
        val img = { n: Int -> ImageData(ImageSource(byteArrayOf(n.toByte()), 10, 10), Affine.IDENTITY) }
        val p = p0.importImages(dl, listOf(img(1), img(2), img(3)))
        assertEquals(4, p.frameCount)
        assertEquals(3, p.currentFrame)
        assertTrue(p.strokesAt(dl, 1).single().image != null)
        assertTrue(p.strokesAt(dl, 0).isEmpty())
    }
}
