package com.animationstudio.domain

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import kotlin.math.hypot

/** Prova a ponte JNI das réguas (a geometria é testada em C++ em studio_guides_test.cpp). */
class GuidesTest {
    @Test fun circleSnapsToTheOutline() {
        val g = Guide(GuideKind.ELLIPSE, 100f, 100f, 50f, 50f)
        val r = g.snap(100f + 80f, 100f)
        assertEquals(150f, r[0], 0.05f)
        assertEquals(100f, r[1], 0.05f)
        assertEquals(30f, r[2], 0.05f)
    }

    @Test fun mirrorReflectsAcrossTheAxis() {
        val g = Guide(GuideKind.MIRROR, 100f, 0f, rot = (Math.PI / 2).toFloat())
        val m = g.mirror(floatArrayOf(60f, 10f), 1)
        assertEquals(140f, m[0], 0.01f)
        assertEquals(10f, m[1], 0.01f)
    }

    @Test fun radialMirrorGivesCountMinusOneCopies() {
        val g = Guide(GuideKind.MIRROR, 0f, 0f, count = 6)
        assertEquals(5 * 2, g.mirror(floatArrayOf(10f, 0f), 1).size)
    }

    @Test fun assistShapesCloseAndStayInTheirBox() {
        val sq = AssistShapes.outline(AssistShape.SQUARE, 0f, 0f, 40f, 10f)
        assertTrue(sq.size >= 8)
        assertEquals(sq[0], sq[sq.size - 2], 0.01f)
        assertEquals(sq[1], sq[sq.size - 1], 0.01f)
        val c = AssistShapes.outline(AssistShape.CIRCLE, 0f, 0f, 100f, 100f)
        for (i in c.indices step 2) assertEquals(50f, hypot(c[i] - 50f, c[i + 1] - 50f), 0.6f)
    }
}
