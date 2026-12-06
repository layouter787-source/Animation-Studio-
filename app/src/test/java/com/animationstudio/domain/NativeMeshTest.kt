package com.animationstudio.domain

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/** Prova a ponte JNI da ferramenta Mesh (a lógica é testada em C++ em studio_mesh_test.cpp). */
class NativeMeshTest {
    @Test fun drawSmudgeKeyAndRigIntegration() {
        val l = 9101L
        NativeMesh.nClear(l); NativeRig.nRemoveLayer(l)
        NativeRig.nSetFrames(l, 10)
        val b = NativeRig.addBone(l, -1, "osso", "", 0f, 0f, 0f, 5f)
        assertTrue(b > 0)
        val n = NativeMesh.drawMesh(l, floatArrayOf(10f, 10f, 110f, 10f, 110f, 110f, 10f, 110f), 20f)
        assertTrue(n > 16)
        assertTrue(NativeMesh.nTriangles(l).size >= 3 * 16)
        assertEquals(n * 2, NativeMesh.nPoints(l).size)
        assertTrue(NativeMesh.nKey(l, 0))
        assertTrue(NativeMesh.nSmudge(l, 60f, 60f, 500f, 1f, 20f, 0f) > 0)
        assertTrue(NativeMesh.nKey(l, 9))
        // keyframes de malha de 0 a 9 = 10 frames de pose: o motor híbrido passa a ver o layer como Rigged
        assertEquals(RigMode.RIGGED, NativeRig.detect(l).mode)
        assertTrue(NativeMesh.nRemoveKey(l, 9))
        assertTrue(NativeMesh.nPose(l, 0))
        NativeMesh.nClear(l); NativeRig.nRemoveLayer(l)
    }

    @Test fun generateWarpCutAndPersistence() {
        val l = 9102L
        NativeMesh.nClear(l)
        val w = 80; val h = 80
        val px = IntArray(w * h)
        for (y in 0 until h) for (x in 0 until w) if ((x - 40) * (x - 40) + (y - 40) * (y - 40) <= 30 * 30) px[y * w + x] = 0xFFFF0000.toInt()
        val n = NativeMesh.generateMesh(l, px, w, h, 8f)
        assertTrue(n > 10)
        assertTrue(NativeMesh.nCut(l, 40f, 0f, 40f, 80f) > 0)
        assertEquals(0, NativeMesh.generateMesh(l, IntArray(4), 80, 80, 8f))  // array curto: recusado
        NativeMesh.generateMesh(l, px, w, h, 8f)
        NativeMesh.nSmudge(l, 40f, 40f, 20f, 1f, 5f, 0f)
        val out = NativeMesh.nWarp(l, px, w, h)
        assertTrue(out != null && out.size == w * h)
        NativeMesh.nKey(l, 3)
        val t = NativeMesh.toText(l)
        assertTrue(NativeMesh.fromText(9103L, t))
        assertEquals(t, NativeMesh.toText(9103L))
        assertFalse(NativeMesh.fromText(9104L, "lixo"))
        NativeMesh.nClear(l); NativeMesh.nClear(9103L); NativeMesh.nClear(9104L)
        NativeRig.nRemoveLayer(l)
    }

    @Test fun skinFollowsBones() {
        val l = 9105L
        NativeMesh.nClear(l); NativeRig.nRemoveLayer(l)
        NativeRig.nSetFrames(l, 10)
        val w = 80; val h = 80
        val px = IntArray(w * h)
        for (y in 20 until 60) for (x in 10 until 70) px[y * w + x] = 0xFF00FF00.toInt()
        assertTrue(NativeMesh.generateMesh(l, px, w, h, 8f) > 4)
        assertFalse(NativeMesh.nSkin(l, 3))  // sem ossos
        val b = NativeRig.addBoneWorld(l, -1, "a", 10f, 40f, 70f, 40f)
        assertTrue(b > 0)
        assertTrue(NativeMesh.nSkin(l, 3))   // sem keyframe: fica como o repouso
        val before = NativeMesh.nPoints(l).copyOf()
        assertTrue(NativeRig.nPoseDrag(l, b, 3, 10f, 100f))  // roda o osso para baixo
        assertTrue(NativeMesh.nSkin(l, 3))
        val after = NativeMesh.nPoints(l)
        var moved = false
        for (i in before.indices) if (kotlin.math.abs(before[i] - after[i]) > 1f) moved = true
        assertTrue(moved)
        NativeMesh.nClear(l); NativeRig.nRemoveLayer(l)
    }
}
