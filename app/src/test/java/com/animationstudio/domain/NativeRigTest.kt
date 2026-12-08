package com.animationstudio.domain

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import kotlin.math.PI
import kotlin.math.abs
import kotlin.math.atan2
import kotlin.math.hypot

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

    @Test fun rotationsInterpolateAcrossThePiBoundaryByTheShortArc() {
        val layer = 9011L
        NativeRig.nRemoveLayer(layer)
        NativeRig.nSetFrames(layer, 11)
        val bone = NativeRig.addBoneWorld(layer, -1, "rotor", 0f, 0f, 20f, 0f)
        assertTrue(bone > 0)
        assertTrue(NativeRig.nSetKey(layer, bone, 0, Math.toRadians(179.0).toFloat(), 0f, 0f))
        assertTrue(NativeRig.nSetKey(layer, bone, 10, Math.toRadians(-179.0).toFloat(), 0f, 0f))

        val pose = NativeRig.nPose(layer, 5)
        val angle = atan2(pose[4] - pose[2], pose[3] - pose[1])
        assertTrue("deve interpolar perto de 180°, não passar por 0°", abs(abs(angle) - PI.toFloat()) < 0.02f)
        NativeRig.nRemoveLayer(layer)
    }

    @Test fun poseDragMovesTheTipInTheFingerDirection() {
        val layer = 9014L
        NativeRig.nRemoveLayer(layer)
        NativeRig.nSetFrames(layer, 4)
        val bone = NativeRig.addBoneWorld(layer, -1, "osso", 0f, 0f, 100f, 0f)
        assertTrue(bone > 0)

        assertTrue(NativeRig.nPoseDrag(layer, bone, 1, -100f, 0f))
        var pose = NativeRig.nPose(layer, 1)
        assertTrue("arrastar para a esquerda deve levar a ponta para a esquerda", pose[3] < -99f)

        assertTrue(NativeRig.nPoseDrag(layer, bone, 2, 100f, 0f))
        pose = NativeRig.nPose(layer, 2)
        assertTrue("arrastar para a direita deve levar a ponta para a direita", pose[3] > 99f)
        NativeRig.nRemoveLayer(layer)
    }

    @Test fun twoBoneIkHitsTargetAndKeepsBothBendSolutionsConsistent() {
        val layer = 9012L
        NativeRig.nRemoveLayer(layer)
        NativeRig.nSetFrames(layer, 8)
        val upper = NativeRig.addBoneWorld(layer, -1, "braço", 0f, 0f, 60f, 0f)
        val lower = NativeRig.addBoneWorld(layer, upper, "antebraço", 60f, 0f, 60f, 45f)
        assertTrue(upper > 0 && lower > 0)

        fun world(frame: Int, id: Int): FloatArray {
            val pose = NativeRig.nPose(layer, frame)
            var i = 0
            while (i + 4 < pose.size) {
                if (pose[i].toInt() == id) return pose.copyOfRange(i + 1, i + 5)
                i += 5
            }
            error("osso $id não encontrado na pose")
        }

        assertTrue(NativeRig.nSolveIK(layer, lower, 2, 80f, 30f, 1))
        var root = world(2, upper)
        var end = world(2, lower)
        assertTrue(hypot(end[2] - 80f, end[3] - 30f) < 0.05f)
        var cross = (80f - root[0]) * (root[3] - root[1]) - (30f - root[1]) * (root[2] - root[0])
        assertTrue("sinal positivo mantém o cotovelo num lado", cross < 0f)

        assertTrue(NativeRig.nSolveIK(layer, lower, 3, 80f, 30f, -1))
        root = world(3, upper)
        end = world(3, lower)
        assertTrue(hypot(end[2] - 80f, end[3] - 30f) < 0.05f)
        cross = (80f - root[0]) * (root[3] - root[1]) - (30f - root[1]) * (root[2] - root[0])
        assertTrue("sinal negativo inverte apenas o lado da dobra", cross > 0f)
        NativeRig.nRemoveLayer(layer)
    }

    @Test fun childJointBaseIsASelectablePivot() {
        val layer = 9013L
        NativeRig.nRemoveLayer(layer)
        NativeRig.nSetFrames(layer, 4)
        val upper = NativeRig.addBoneWorld(layer, -1, "braço", 0f, 0f, 100f, 0f)
        val lower = NativeRig.addBoneWorld(layer, upper, "antebraço", 100f, 0f, 100f, 60f)
        assertTrue(upper > 0 && lower > 0)

        val hit = NativeRig.nHit(layer, 0, 100f, 0f, 8f)
        assertEquals(upper, hit[0])
        assertEquals(1, hit[1])
        assertTrue(NativeRig.nPoseDrag(layer, upper, 1, 0f, 100f))
        val after = NativeRig.nPose(layer, 1)
        // A articulação acompanha a ponta do pai: não pode aparecer um intervalo entre os ossos.
        assertEquals(after[3], after[6], 1e-3f)
        assertEquals(after[4], after[7], 1e-3f)
        NativeRig.nRemoveLayer(layer)
    }

    @Test fun skeletonSupportsBranchesFromBothEndsOfOneBone() {
        val layer = 9020L
        NativeRig.nRemoveLayer(layer)
        NativeRig.nSetFrames(layer, 8)
        val torso = NativeRig.addBoneWorld(layer, -1, "tronco", 100f, 100f, 100f, 20f)
        val armLeft = NativeRig.addBoneWorld(layer, torso, "braço esquerdo", 0f, 0f, 55f, 20f, true)
        val armRight = NativeRig.addBoneWorld(layer, torso, "braço direito", 0f, 0f, 145f, 20f, true)
        val legLeft = NativeRig.addBoneWorld(layer, torso, "perna esquerda", 0f, 0f, 75f, 170f, false)
        val legRight = NativeRig.addBoneWorld(layer, torso, "perna direita", 0f, 0f, 125f, 170f, false)
        assertTrue(torso > 0 && armLeft > 0 && armRight > 0 && legLeft > 0 && legRight > 0)

        fun bone(frame: Int, id: Int): FloatArray {
            val pose = NativeRig.nPose(layer, frame)
            var i = 0
            while (i + 4 < pose.size) {
                if (pose[i].toInt() == id) return pose.copyOfRange(i + 1, i + 5)
                i += 5
            }
            error("bone $id not found")
        }
        val torsoRest = bone(0, torso)
        assertEquals(torsoRest[2], bone(0, armLeft)[0], 1e-3f)
        assertEquals(torsoRest[2], bone(0, armRight)[0], 1e-3f)
        assertEquals(torsoRest[0], bone(0, legLeft)[0], 1e-3f)
        assertEquals(torsoRest[0], bone(0, legRight)[0], 1e-3f)
        assertTrue(NativeRig.nSetParent(layer, legRight, torso, false))
        assertFalse(NativeRig.nSetParent(layer, torso, legRight, true))

        assertTrue(NativeRig.nPoseDrag(layer, torso, 2, 180f, 100f))
        val movedTorso = bone(2, torso)
        assertEquals(movedTorso[0], bone(2, legLeft)[0], 1e-3f)
        assertEquals(movedTorso[1], bone(2, legRight)[1], 1e-3f)

        val saved = NativeRig.toText(layer)
        assertTrue(saved.startsWith("RIG5\n"))
        assertTrue(NativeRig.fromText(9021L, saved))
        NativeRig.nRemoveLayer(layer)
        val restoredPose = NativeRig.nPose(9021L, 2)
        val restoredTorso = restoredPose.copyOfRange(1, 5)
        val restoredLeg = restoredPose.copyOfRange(16, 20)
        assertEquals(restoredTorso[0], restoredLeg[0], 1e-3f)
        assertEquals(restoredTorso[1], restoredLeg[1], 1e-3f)
        NativeRig.nRemoveLayer(9021L)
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

    @Test fun selectedElementStrokeTargetsPersistInRigText() {
        val layer = 9030L
        val restoredLayer = 9031L
        NativeRig.nRemoveLayer(layer)
        NativeRig.nRemoveLayer(restoredLayer)
        NativeRig.nSetFrames(layer, 12)
        val bone = NativeRig.addBoneWorld(layer, -1, "tronco", 0f, 0f, 0f, 40f)
        assertTrue(bone > 0)
        assertTrue(NativeRig.nSetTargetStrokes(layer, longArrayOf(501L, 503L, 502L)))
        assertEquals(listOf(501L, 502L, 503L), NativeRig.nTargetStrokes(layer).toList())
        assertFalse(NativeRig.nSetTargetStrokes(layer, longArrayOf(501L, 501L)))
        val saved = NativeRig.toText(layer)
        assertTrue(saved.startsWith("RIG5\n"))
        assertTrue(NativeRig.fromText(restoredLayer, saved))
        assertEquals(listOf(501L, 502L, 503L), NativeRig.nTargetStrokes(restoredLayer).toList())
        assertEquals(saved, NativeRig.toText(restoredLayer))
        NativeRig.nRemoveLayer(layer)
        NativeRig.nRemoveLayer(restoredLayer)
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

    @Test fun advancedPoseBridge() {
        val l = 9020L
        NativeRig.nRemoveLayer(l)
        NativeRig.nSetFrames(l, 12)
        var prev = -1
        val ids = IntArray(4)
        for (i in 0 until 4) {
            ids[i] = if (prev < 0) NativeRig.addBoneWorld(l, -1, "osso", 0f, 0f, 50f, 0f)
            else NativeRig.addBoneWorld(l, prev, "osso", 0f, 0f, 50f * (i + 1), 0f)
            assertTrue(ids[i] > 0)
            prev = ids[i]
        }
        // IK de cadeia: a ponta do último osso chega ao alvo
        assertTrue(NativeRig.nSolveChainIK(l, ids[3], 4, 3, 120f, 80f, 1))
        val pose = NativeRig.nPose(l, 3)
        assertEquals(120f, pose[4 * 5 - 2], 0.6f)
        assertEquals(80f, pose[4 * 5 - 1], 0.6f)
        // propriedades e nomes dos ossos
        val bones = NativeRig.bones(l)
        assertEquals(4, bones.size)
        assertEquals(-1, bones[0].parent)
        assertEquals(ids[0], bones[1].parent)
        assertTrue(NativeRig.renameBone(l, ids[0], "ombro"))
        assertEquals("ombro", NativeRig.bones(l)[0].name)
        // keyframes: lista, curva, copiar e limpar pose
        assertEquals(listOf(3), NativeRig.nKeyFrames(l, -1).toList())
        assertTrue(NativeRig.nSetEase(l, ids[0], 3, 1))
        assertEquals(1, NativeRig.nEaseAt(l, ids[0], 3))
        assertEquals(4, NativeRig.nCopyPose(l, 3, 7))
        assertEquals(listOf(3, 7), NativeRig.nKeyFrames(l, ids[0]).toList())
        assertEquals(4, NativeRig.nKeyAll(l, 5))
        assertTrue(NativeRig.nResetPose(l, 5) >= 4)
        assertFalse(NativeRig.nHasKey(l, ids[0], 5))
        // frame < 0 é o repouso: ignora os keyframes
        val rest = NativeRig.nPose(l, -1)
        assertEquals(200f, rest[4 * 5 - 2], 1e-2f)
        // a deformação de pontos segue a pose; o repouso fica igual
        val moved = NativeRig.nDeformPoints(l, 3, floatArrayOf(190f, 0f))
        val still = NativeRig.nDeformPoints(l, -1, floatArrayOf(190f, 0f))
        assertTrue(moved != null && still != null)
        assertEquals(190f, still!![0], 1e-2f)
        assertTrue(hypot(moved!![0] - 190f, moved[1]) > 5f)
        NativeRig.nRemoveLayer(l)
    }

    @Test fun stretchBridge() {
        val l = 9040L
        NativeRig.nRemoveLayer(l)
        NativeRig.nSetFrames(l, 8)
        val a = NativeRig.addBoneWorld(l, -1, "osso", 0f, 0f, 100f, 0f)
        assertTrue(a > 0)
        assertEquals(1f, NativeRig.nStretchAt(l, a, 3), 1e-6f)
        assertTrue(NativeRig.nSetStretch(l, a, 3, 2f))
        assertEquals(2f, NativeRig.nStretchAt(l, a, 3), 1e-6f)
        assertEquals(200f, NativeRig.nPose(l, 3)[3], 1e-3f)
        assertTrue(NativeRig.nSetStretch(l, a, 3, 50f))
        assertEquals(4f, NativeRig.nStretchAt(l, a, 3), 1e-6f)
        assertTrue(NativeRig.nPoseStretch(l, a, 5, 0f, 150f))
        assertEquals(1.5f, NativeRig.nStretchAt(l, a, 5), 1e-3f)
        val text = NativeRig.toText(l)
        assertTrue(NativeRig.fromText(9041L, text))
        assertEquals(1.5f, NativeRig.nStretchAt(9041L, a, 5), 1e-3f)
        NativeRig.nRemoveLayer(l); NativeRig.nRemoveLayer(9041L)
    }
}
