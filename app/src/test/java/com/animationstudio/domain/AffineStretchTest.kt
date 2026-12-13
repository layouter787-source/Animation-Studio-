package com.animationstudio.domain

import org.junit.Assert.assertEquals
import org.junit.Test

class AffineStretchTest {
    @Test fun stretchKeepsTheAnchorAndOnlyScalesAlongTheAxis() {
        val anchor = Point(10f, 20f)
        val a = Affine.stretchAlong(anchor, 1f, 0f, 2f)
        val fixed = a.map(anchor)
        assertEquals(10f, fixed.x, 1e-4f); assertEquals(20f, fixed.y, 1e-4f)
        val p = a.map(Point(15f, 30f))  // 5 à direita da âncora vira 10; a altura não muda
        assertEquals(20f, p.x, 1e-4f); assertEquals(30f, p.y, 1e-4f)
        // eixo diagonal: um ponto ao longo do eixo estica, um ponto perpendicular fica igual
        val r = 0.70710678f
        val d = Affine.stretchAlong(Point(0f, 0f), r, r, 0.5f)
        val along = d.map(Point(2f * r, 2f * r))
        assertEquals(r, along.x, 1e-4f); assertEquals(r, along.y, 1e-4f)
        val perp = d.map(Point(-r, r))
        assertEquals(-r, perp.x, 1e-4f); assertEquals(r, perp.y, 1e-4f)
    }
}
