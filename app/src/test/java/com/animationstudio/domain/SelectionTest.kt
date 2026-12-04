package com.animationstudio.domain

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

/** Prova a ponte JNI da seleção (a lógica é testada em C++ em studio_select_test.cpp). */
class SelectionTest {
    private val w = 40
    private val h = 30
    private fun count(m: ByteArray) = m.count { it.toInt() != 0 }

    @Test fun shapesAndPolygon() {
        assertEquals(100, count(NativeSelect.nShape(w, h, 1, 5f, 5f, 15f, 15f, 0)))
        val e = count(NativeSelect.nShape(w, h, 1, 5f, 5f, 15f, 15f, 1))
        assertTrue(e in 60..99)
        val tri = floatArrayOf(0f, 0f, 20f, 0f, 0f, 20f)
        assertTrue(count(NativeSelect.nPolygon(w, h, 1, tri, 3)) in 180..220)
    }

    @Test fun wandSelectsTheConnectedColor() {
        val px = IntArray(w * h) { -1 }
        for (y in 5 until 15) for (x in 5 until 15) px[y * w + x] = 0xFF000000.toInt()
        assertEquals(100, count(NativeSelect.nWand(px, w, h, 8, 8, 10, 1)))
        assertEquals(w * h - 100, count(NativeSelect.nWand(px, w, h, 0, 0, 10, 1)))
    }

    @Test fun combineInvertResizeBounds() {
        val a = NativeSelect.nShape(w, h, 1, 0f, 0f, 10f, 10f, 0)
        val b = NativeSelect.nShape(w, h, 1, 5f, 5f, 15f, 15f, 0)
        assertEquals(175, count(NativeSelect.nCombine(a, b, w * h, SelOp.ADD)))
        assertEquals(75, count(NativeSelect.nCombine(a, b, w * h, SelOp.SUBTRACT)))
        assertEquals(w * h - 100, count(NativeSelect.nInvert(a, w * h)))
        assertTrue(count(NativeSelect.nResize(a, w, h, 2)) > 100)
        // b não encosta na borda da folha: as bordas da folha não são contraídas (ver studio_select.hpp)
        assertEquals(36, count(NativeSelect.nResize(b, w, h, -2)))
        val bb = NativeSelect.nBounds(b, w, h)
        assertEquals(listOf(5, 5, 15, 15, 100), bb.toList())
        assertEquals(100, count(NativeSelect.nCrop(b, w, h, 5, 5, 15, 15)))
        assertEquals(16, NativeSelect.nOutline(b, w, h, 1).size)
    }
}
