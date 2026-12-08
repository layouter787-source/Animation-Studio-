package com.animationstudio.domain

/** Modo de animação de um layer (Hybrid Animation Engine). */
enum class RigMode(val code: Int) {
    TRADITIONAL(0), RIGGED(1), HYBRID(2);

    companion object {
        fun of(code: Int): RigMode = values().firstOrNull { it.code == code } ?: TRADITIONAL
    }
}

/** Resultado da deteção de um layer. */
data class LayerDetection(
    val mode: RigMode,
    val autoMode: RigMode,
    val manual: Boolean,
    val usageRatio: Float,
    val hasBones: Boolean,
    val partial: Boolean,
    val drawnAfterBones: Boolean,
    val framesWithBones: Int,
    val totalFrames: Int,
    val changed: Boolean,
    val previous: RigMode,
    /** Regiões rigadas, ex.: "arm_l". */
    val regions: List<String>,
)

/** Eventos que vêm de fora do modelo; as alterações aos bones/keyframes já disparam a deteção sozinhas. */
object RigEvent {
    const val FIRST_BONE = 0
    const val LAST_BONE_DELETED = 1
    const val KEYFRAME_ADDED = 2
    const val KEYFRAME_REMOVED = 3
    const val NEW_DRAWING = 4
    const val PASTE = 5
    const val PROJECT_OPENED = 6
    const val FRAME_CHANGED = 7
}

/**
 * Ponte JNI do motor híbrido (studio_rig.hpp): hierarquia de bones, keyframes, deteção Traditional/Rigged/Hybrid, override
 * manual e cores dos badges. Toda a lógica é do C++; aqui só se chama o motor. Chamar de um fio de fundo.
 */
object NativeRig {
    init {
        val path = System.getProperty("studio.native.path")
        if (path != null) System.load(path) else System.loadLibrary("animation_engine")
    }

    @JvmStatic external fun nRemoveLayer(layer: Long)
    @JvmStatic external fun nSetFrames(layer: Long, n: Int)
    @JvmStatic external fun nSyncStructure(sourceLayer: Long, targetLayers: LongArray): Boolean
    @JvmStatic external fun nSyncPoseAtFrame(sourceLayer: Long, targetLayers: LongArray, frame: Int): Boolean
    @JvmStatic external fun nAddBone(layer: Long, parent: Int, name: ByteArray, region: ByteArray, rx: Float, ry: Float, rot: Float, len: Float): Int
    @JvmStatic external fun nRemoveBone(layer: Long, bone: Int): Boolean
    @JvmStatic external fun nSetKey(layer: Long, bone: Int, frame: Int, rot: Float, tx: Float, ty: Float): Boolean
    @JvmStatic external fun nRemoveKey(layer: Long, bone: Int, frame: Int): Boolean
    @JvmStatic external fun nSetMesh(layer: Long, frame: Int, on: Boolean): Boolean
    @JvmStatic external fun nMarkDrawn(layer: Long, frame: Int, on: Boolean): Boolean
    @JvmStatic external fun nSetCoverage(layer: Long, c: Float)
    @JvmStatic external fun nSetOverride(layer: Long, mode: Int)
    @JvmStatic external fun nEvent(layer: Long, ev: Int)
    @JvmStatic external fun nDetect(layer: Long): FloatArray
    @JvmStatic external fun nRegions(layer: Long): ByteArray
    @JvmStatic external fun nToText(layer: Long): ByteArray
    @JvmStatic external fun nFromText(layer: Long, text: ByteArray): Boolean
    @JvmStatic external fun nBadgeColor(mode: Int): Int
    @JvmStatic external fun nMicroAnimation(from: Int, to: Int): Boolean
    @JvmStatic external fun nAddBoneWorld(layer: Long, parent: Int, name: ByteArray, region: ByteArray, x0: Float, y0: Float, x1: Float, y1: Float, parentAtTip: Boolean): Int
    @JvmStatic external fun nPose(layer: Long, frame: Int): FloatArray
    @JvmStatic external fun nPoseRest(layer: Long, frame: Int): FloatArray
    @JvmStatic external fun nPoseDrag(layer: Long, bone: Int, frame: Int, x: Float, y: Float): Boolean
    @JvmStatic external fun nHit(layer: Long, frame: Int, x: Float, y: Float, tol: Float): IntArray
    @JvmStatic external fun nHasKey(layer: Long, bone: Int, frame: Int): Boolean
    @JvmStatic external fun nHasBones(layer: Long): Boolean
    @JvmStatic external fun nPoseShift(layer: Long, bone: Int, frame: Int, dx: Float, dy: Float): Boolean
    @JvmStatic external fun nSetLimits(layer: Long, bone: Int, minRadians: Float, maxRadians: Float): Boolean
    @JvmStatic external fun nSetInfluenceRadius(layer: Long, bone: Int, radius: Float): Boolean
    @JvmStatic external fun nInfluenceRadius(layer: Long, bone: Int): Float
    @JvmStatic external fun nSetBendy(layer: Long, bone: Int, enabled: Boolean, segments: Int): Boolean
    @JvmStatic external fun nIsBendy(layer: Long, bone: Int): Boolean
    @JvmStatic external fun nBoneCurves(layer: Long, frame: Int): FloatArray
    @JvmStatic external fun nBendyHandles(layer: Long, frame: Int): FloatArray
    @JvmStatic external fun nHitBendyHandle(layer: Long, bone: Int, frame: Int, x: Float, y: Float, tolerance: Float): Int
    @JvmStatic external fun nSetBendyHandleFromPoint(layer: Long, bone: Int, side: Int, frame: Int, x: Float, y: Float): Boolean
    @JvmStatic external fun nResetBendyHandles(layer: Long, bone: Int, side: Int): Boolean
    @JvmStatic external fun nHasManualBendyHandles(layer: Long, bone: Int): Boolean
    @JvmStatic external fun nSetPoleTarget(layer: Long, endBone: Int, x: Float, y: Float): Boolean
    @JvmStatic external fun nClearPoleTarget(layer: Long, endBone: Int): Boolean
    @JvmStatic external fun nHasPoleTarget(layer: Long, endBone: Int): Boolean
    @JvmStatic external fun nPoleTarget(layer: Long, endBone: Int): FloatArray
    @JvmStatic external fun nPaintWeight(layer: Long, bone: Int, x: Float, y: Float, radius: Float, value: Float): Boolean
    @JvmStatic external fun nClearWeights(layer: Long, bone: Int)
    @JvmStatic external fun nSetParent(layer: Long, bone: Int, parent: Int, parentAtTip: Boolean): Boolean
    @JvmStatic external fun nMoveBone(layer: Long, bone: Int, direction: Int): Boolean
    @JvmStatic external fun nSolveIK(layer: Long, endBone: Int, frame: Int, x: Float, y: Float, bendSign: Int): Boolean
    @JvmStatic external fun nSolveIKAdvanced(layer: Long, endBone: Int, frame: Int, x: Float, y: Float, bendSign: Int, chainLength: Int, iterations: Int, influence: Float): Boolean
    @JvmStatic external fun nBoneTree(layer: Long): IntArray
    @JvmStatic external fun nDeformPoints(layer: Long, frame: Int, xy: FloatArray): FloatArray?
    @JvmStatic external fun nSetTargetStrokes(layer: Long, ids: LongArray): Boolean
    @JvmStatic external fun nTargetStrokes(layer: Long): LongArray
    @JvmStatic external fun nHasExplicitTarget(layer: Long): Boolean

    fun addBone(layer: Long, parent: Int, name: String, region: String, rx: Float, ry: Float, rot: Float, len: Float): Int =
        nAddBone(layer, parent, name.toByteArray(Charsets.UTF_8), region.toByteArray(Charsets.UTF_8), rx, ry, rot, len)

    /** Cria um bone arrastando de (x0,y0) a (x1,y1); com pai nasce na ponta dele. Devolve o id ou -1. */
    fun addBoneWorld(layer: Long, parent: Int, name: String, x0: Float, y0: Float, x1: Float, y1: Float, parentAtTip: Boolean = true): Int =
        nAddBoneWorld(layer, parent, name.toByteArray(Charsets.UTF_8), ByteArray(0), x0, y0, x1, y1, parentAtTip)

    /** Força um modo (toque longo no badge); null volta à deteção automática. */
    fun setOverride(layer: Long, mode: RigMode?) = nSetOverride(layer, mode?.code ?: -1)

    fun detect(layer: Long): LayerDetection {
        val d = nDetect(layer)
        val regions = String(nRegions(layer), Charsets.UTF_8).split(',').filter { it.isNotEmpty() }
        return LayerDetection(
            mode = RigMode.of(d[0].toInt()), autoMode = RigMode.of(d[1].toInt()), manual = d[2] > 0.5f, usageRatio = d[3],
            hasBones = d[4] > 0.5f, partial = d[5] > 0.5f, drawnAfterBones = d[6] > 0.5f, framesWithBones = d[7].toInt(),
            totalFrames = d[8].toInt(), changed = d[9] > 0.5f, previous = RigMode.of(d[10].toInt()), regions = regions,
        )
    }

    fun badgeColor(mode: RigMode): Int = nBadgeColor(mode.code)
    fun wantsMicroAnimation(from: RigMode, to: RigMode): Boolean = nMicroAnimation(from.code, to.code)
    fun toText(layer: Long): String = String(nToText(layer), Charsets.UTF_8)
    fun fromText(layer: Long, text: String): Boolean = nFromText(layer, text.toByteArray(Charsets.UTF_8))
}
