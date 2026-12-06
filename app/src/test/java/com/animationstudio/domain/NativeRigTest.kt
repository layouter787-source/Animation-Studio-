package com.animationstudio.domain

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/** Prova a ponte JNI do motor híbrido (a lógica é testada em C++ em studio_rig_test.cpp). */
class NativeRigTest {
    @Test fun detectsTraditionalRiggedHybrid() {
        val l = 9001L
        NativeRig.nRemoveLayer(l)
        NativeRig.nSetFrames(l, 20)
        assertEquals(RigMode.TRADITIONAL, NativeRig.detect(l).mode)
        val b = NativeRig.addBone(l, -1, "braço", "", 0f, 0f, 0f, 10f)
        assertTrue(b > 0)
        assertEquals(RigMode.TRADITIONAL, NativeRig.detect(l).mode)  // bones sem keyframes
        NativeRig.nSetKey(l, b, 0, 0f, 0f, 0f)
        NativeRig.nSetKey(l, b, 3, 1f, 0f, 0f)
        val h = NativeRig.detect(l)
        assertEquals(RigMode.HYBRID, h.mode)
        assertTrue(h.changed)
        assertTrue(NativeRig.wantsMicroAnimation(h.previous, h.mode))
        NativeRig.nSetKey(l, b, 18, 0f, 0f, 0f)
        assertEquals(RigMode.RIGGED, NativeRig.detect(l).mode)
        NativeRig.setOverride(l, RigMode.TRADITIONAL)
        val m = NativeRig.detect(l)
        assertTrue(m.manual)
        assertEquals(RigMode.RIGGED, m.autoMode)
        NativeRig.setOverride(l, null)
        assertFalse(NativeRig.detect(l).manual)
        NativeRig.nRemoveLayer(l)
    }

    @Test fun regionsAndPersistence() {
        val l = 9002L
        NativeRig.nRemoveLayer(l)
        NativeRig.nSetFrames(l, 10)
        val b = NativeRig.addBone(l, -1, "mão esquerda", "arm_l", 0f, 0f, 0f, 5f)
        NativeRig.nSetKey(l, b, 0, 0f, 0f, 0f)
        NativeRig.nSetKey(l, b, 9, 0f, 0f, 0f)
        val d = NativeRig.detect(l)
        assertTrue(d.partial)
        assertEquals(RigMode.HYBRID, d.mode)
        assertEquals(listOf("arm_l"), d.regions)
        val text = NativeRig.toText(l)
        assertTrue(NativeRig.fromText(9003L, text))
        assertEquals(text, NativeRig.toText(9003L))
        assertFalse(NativeRig.fromText(9004L, "lixo"))
        assertEquals(0xFF9C27B0.toInt(), NativeRig.badgeColor(RigMode.RIGGED))
        NativeRig.nRemoveLayer(l); NativeRig.nRemoveLayer(9003L); NativeRig.nRemoveLayer(9004L)
    }

    @Test fun screenEditing() {
        val l = 9010L
        NativeRig.nRemoveLayer(l)
        NativeRig.nSetFrames(l, 10)
        val a = NativeRig.addBoneWorld(l, -1, "a", 100f, 100f, 200f, 100f)
        assertTrue(a > 0)
        assertEquals(-1, NativeRig.addBoneWorld(l, -1, "curto", 5f, 5f, 5f, 5f))
        val p = NativeRig.nPose(l, 0)
        assertEquals(5, p.size)
        assertEquals(200f, p[3], 1e-3f)
        assertFalse(NativeRig.nHasKey(l, a, 3))
        assertTrue(NativeRig.nPoseDrag(l, a, 3, 100f, 0f))
        assertTrue(NativeRig.nHasKey(l, a, 3))
        assertEquals(0f, NativeRig.nPose(l, 3)[4], 1e-2f)
        val h = NativeRig.nHit(l, 3, 100f, 0f, 8f)
        assertEquals(a, h[0]); assertEquals(1, h[1])
        assertEquals(-1, NativeRig.nHit(l, 3, 900f, 900f, 8f)[0])
        assertEquals(2, NativeRig.nHit(l, 3, 100f, 100f, 8f)[1])  // base do osso raiz
        assertTrue(NativeRig.nHasBones(l))
        assertTrue(NativeRig.nPoseShift(l, a, 5, 10f, 0f))
        assertFalse(NativeRig.nHasBones(424242L))
        NativeRig.nRemoveLayer(l)
    }
}
