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
        assertTrue(saved.startsWith("RIG6\n"))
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
        assertTrue(saved.startsWith("RIG6\n"))
        assertTrue(NativeRig.fromText(restoredLayer, saved))
        assertEquals(listOf(501L, 502L, 503L), NativeRig.nTargetStrokes(restoredLayer).toList())
        assertEquals(saved, NativeRig.toText(restoredLayer))
        NativeRig.nRemoveLayer(layer)
        NativeRig.nRemoveLayer(restoredLayer)
    }

    @Test fun bendyBoneCurveIsExposedAndPersisted() {
        val layer=9040L;val restored=9041L
        NativeRig.nRemoveLayer(layer);NativeRig.nRemoveLayer(restored)
        NativeRig.nSetFrames(layer,5)
        val spine=NativeRig.addBoneWorld(layer,-1,"espinha",0f,0f,100f,0f)
        val neck=NativeRig.addBoneWorld(layer,spine,"pescoço",100f,0f,100f,70f)
        assertTrue(spine>0&&neck>0)
        assertTrue(NativeRig.nSetBendy(layer,spine,true,8))
        assertTrue(NativeRig.nIsBendy(layer,spine))
        val curve=NativeRig.nBoneCurves(layer,0)
        assertTrue(curve.size>=20)
        assertEquals(spine.toFloat(),curve[0],0.01f)
        assertEquals(9f,curve[1],0.01f)
        val saved=NativeRig.toText(layer)
        assertTrue(saved.startsWith("RIG6\n"))
        assertTrue(NativeRig.fromText(restored,saved)&&NativeRig.nIsBendy(restored,spine))
        assertEquals(saved,NativeRig.toText(restored))
        NativeRig.nRemoveLayer(layer);NativeRig.nRemoveLayer(restored)
    }

    @Test fun poleTargetOverridesBendSignAndPersists() {
        val layer=9050L;val restored=9051L
        NativeRig.nRemoveLayer(layer);NativeRig.nRemoveLayer(restored);NativeRig.nSetFrames(layer,6)
        val upper=NativeRig.addBoneWorld(layer,-1,"superior",0f,0f,60f,0f)
        val lower=NativeRig.addBoneWorld(layer,upper,"inferior",60f,0f,60f,45f)
        assertTrue(upper>0&&lower>0&&NativeRig.nSetPoleTarget(layer,lower,40f,100f))
        assertTrue(NativeRig.nHasPoleTarget(layer,lower))
        assertTrue(NativeRig.nSolveIK(layer,lower,2,80f,30f,1))
        val pose=NativeRig.nPose(layer,2)
        fun world(id:Int):FloatArray{var i=0;while(i+4<pose.size){if(pose[i].toInt()==id)return pose.copyOfRange(i+1,i+5);i+=5};error("osso $id não encontrado")}
        val root=world(upper);val end=world(lower)
        assertTrue(hypot(end[2]-80f,end[3]-30f)<0.05f)
        val cross=(80f-root[0])*(root[3]-root[1])-(30f-root[1])*(root[2]-root[0])
        assertTrue("Pole Target deve controlar o lado da dobra",cross>0f)
        val saved=NativeRig.toText(layer);assertTrue(saved.startsWith("RIG6\n"))
        assertTrue(NativeRig.fromText(restored,saved)&&NativeRig.nHasPoleTarget(restored,lower))
        assertEquals(saved,NativeRig.toText(restored))
        assertTrue(NativeRig.nClearPoleTarget(restored,lower));assertFalse(NativeRig.nHasPoleTarget(restored,lower))
        NativeRig.nRemoveLayer(layer);NativeRig.nRemoveLayer(restored)
    }

    @Test fun bendyHandlesCanBeDraggedAndResetToAutomatic() {
        val layer=9052L;NativeRig.nRemoveLayer(layer);NativeRig.nSetFrames(layer,4)
        val spine=NativeRig.addBoneWorld(layer,-1,"espinha",0f,0f,100f,0f)
        val neck=NativeRig.addBoneWorld(layer,spine,"pescoço",100f,0f,100f,70f)
        assertTrue(spine>0&&neck>0)
        // O teste valida duas curvas; cada osso precisa ativar B-Bone explicitamente.
        assertTrue(NativeRig.nSetBendy(layer,spine,true,8))
        assertTrue(NativeRig.nSetBendy(layer,neck,true,8))
        val handles=NativeRig.nBendyHandles(layer,0);assertEquals(18,handles.size)
        assertEquals(spine.toFloat(),handles[0],0.01f)
        assertEquals(neck.toFloat(),handles[9],0.01f)
        assertEquals(1,NativeRig.nHitBendyHandle(layer,spine,0,handles[3],handles[4],3f))
        assertTrue(NativeRig.nSetBendyHandleFromPoint(layer,spine,1,0,40f,55f))
        assertTrue(NativeRig.nHasManualBendyHandles(layer,spine))
        assertTrue(NativeRig.nBendyHandles(layer,0)[4]>1f)
        assertTrue(NativeRig.nResetBendyHandles(layer,spine,0))
        assertFalse(NativeRig.nHasManualBendyHandles(layer,spine))
        assertTrue(NativeRig.toText(layer).startsWith("RIG6\n"))
        NativeRig.nRemoveLayer(layer)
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
