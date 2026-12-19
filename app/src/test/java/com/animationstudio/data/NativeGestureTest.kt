package com.animationstudio.data

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class NativeGestureTest {
    @Test fun twoFingerTapUndoesAndThreeFingerTapRedoes() {
        val h = NativeGesture.nCreate(14f)
        try {
            NativeGesture.nDown(h, 1, 100f, 100f, 0)
            assertTrue(NativeGesture.nDown(h, 2, 200f, 100f, 30) and NativeGesture.CANCEL_STROKE != 0)
            assertTrue(NativeGesture.nPending(h))
            NativeGesture.nUp(h, 1, 100)
            assertEquals(NativeGesture.UNDO, NativeGesture.nUp(h, 2, 120))
            NativeGesture.nDown(h, 1, 0f, 0f, 1000)
            NativeGesture.nDown(h, 2, 40f, 0f, 1010)
            NativeGesture.nDown(h, 3, 80f, 0f, 1020)
            NativeGesture.nUp(h, 1, 1060)
            NativeGesture.nUp(h, 2, 1070)
            assertEquals(NativeGesture.REDO, NativeGesture.nUp(h, 3, 1080))
        } finally {
            NativeGesture.nDestroy(h)
        }
    }

    @Test fun holdingRepeatsAndPinchIsNotATap() {
        val h = NativeGesture.nCreate(14f)
        try {
            NativeGesture.nDown(h, 1, 100f, 100f, 0)
            NativeGesture.nDown(h, 2, 200f, 100f, 10)
            assertEquals(0, NativeGesture.nTick(h, 100))
            assertEquals(NativeGesture.UNDO, NativeGesture.nTick(h, 500))
            NativeGesture.nReset(h)
            NativeGesture.nDown(h, 1, 100f, 100f, 2000)
            NativeGesture.nDown(h, 2, 200f, 100f, 2010)
            NativeGesture.nMove(h, 2, 300f, 100f, 2050)
            NativeGesture.nUp(h, 1, 2100)
            assertEquals(0, NativeGesture.nUp(h, 2, 2110))
        } finally {
            NativeGesture.nDestroy(h)
        }
    }
}
