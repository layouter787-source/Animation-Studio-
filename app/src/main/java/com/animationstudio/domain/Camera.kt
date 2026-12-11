package com.animationstudio.domain

import kotlin.math.hypot
import kotlin.math.max

/**
 * Ponte para a câmera em C++ (studio_camera.hpp, via studio_camera_jni.hpp). Todos os cálculos da câmera (keyframes, easing,
 * trajetória, giros, tremor, suavização, afim e enquadramento) são feitos no C++; o Kotlin só guarda os dados e desenha.
 */
object NativeCamera {
    /** Números por keyframe na lista plana (ver kKeyStride em studio_camera.hpp). */
    const val KEY_STRIDE = 12

    init {
        val path = System.getProperty("studio.native.path")
        if (path != null) System.load(path) else System.loadLibrary("animation_engine")
    }

    /** out (18): cx, cy, zoom, rot, afim (a b c d tx ty), 8 números dos cantos do enquadramento na folha. */
    @JvmStatic external fun nEval(keys: FloatArray, n: Int, shakes: FloatArray, ns: Int, pos: Float, fps: Float, sw: Float, sh: Float, out: FloatArray)

    /** out (14): afim (a b c d tx ty) e 8 números dos cantos. */
    @JvmStatic external fun nState(cx: Float, cy: Float, zoom: Float, rot: Float, sw: Float, sh: Float, out: FloatArray)
    @JvmStatic external fun nPath(keys: FloatArray, n: Int, perSegment: Int): FloatArray
    @JvmStatic external fun nSmooth(keys: FloatArray, n: Int, from: Float, to: Float, radius: Int): FloatArray
    @JvmStatic external fun nSimplify(keys: FloatArray, n: Int, from: Float, to: Float, tol: Float, scale: Float): FloatArray
    @JvmStatic external fun nEase(interp: Int, x1: Float, y1: Float, x2: Float, y2: Float, t: Float): Float
}

/** Interpolação do troço que sai de um keyframe. */
object CameraEase {
    const val LINEAR = 0
    const val EASE_IN = 1
    const val EASE_OUT = 2
    const val EASE_IN_OUT = 3
    const val HOLD = 4
    const val BEZIER = 5

    /** Progressão (0..1) da curva [ease] ao tempo [t]; usa a curva própria (x1, y1, x2, y2) se for BEZIER. */
    fun value(ease: Int, t: Float, x1: Float = 0.42f, y1: Float = 0f, x2: Float = 0.58f, y2: Float = 1f): Float =
        NativeCamera.nEase(ease, x1, y1, x2, y2, t)
}

/**
 * Estado da câmera num keyframe. [cx], [cy] = centro (coordenadas da folha), [zoom] = ampliação (1 = vê a folha inteira;
 * 1,35 = 135%), [rotation] = rotação do enquadramento em radianos (horária).
 * [ease] (e a curva própria [bx1]..[by2] se for BEZIER), [smooth] (trajetória curva em vez de reta) e [turns] (voltas extra na
 * rotação) descrevem o troço que sai deste keyframe até ao seguinte.
 */
data class CameraKey(
    val cx: Float,
    val cy: Float,
    val zoom: Float,
    val rotation: Float,
    val ease: Int = CameraEase.LINEAR,
    val bx1: Float = 0.42f,
    val by1: Float = 0f,
    val bx2: Float = 0.58f,
    val by2: Float = 1f,
    val turns: Int = 0,
    val smooth: Boolean = false,
) {
    private fun state(sw: Float, sh: Float): FloatArray {
        val out = FloatArray(14)
        NativeCamera.nState(cx, cy, zoom, rotation, sw, sh, out)
        return out
    }

    /** Transformação folha → imagem de saída (do tamanho da folha): o centro da câmera vai para o meio da saída. */
    fun outputAffine(sw: Float, sh: Float): Affine {
        val o = state(sw, sh)
        return Affine(o[0], o[1], o[2], o[3], o[4], o[5])
    }

    /** Os quatro cantos do enquadramento na folha (para desenhar o retângulo da câmera). */
    fun rect(sw: Float, sh: Float): List<Point> {
        val o = state(sw, sh)
        if (o[6] == 0f && o[7] == 0f && o[8] == 0f && o[9] == 0f && o[10] == 0f && o[11] == 0f) return emptyList()
        return List(4) { Point(o[6 + 2 * it], o[7 + 2 * it]) }
    }

    companion object {
        fun default(sw: Float, sh: Float) = CameraKey(sw / 2f, sh / 2f, 1f, 0f)
    }
}

/**
 * Tremor (câmera na mão) entre dois frames (por id, como os keyframes). [posAmp] em unidades da folha com zoom 1, [rotAmp] em
 * radianos, [freq] em oscilações por frame; [fadeIn] e [fadeOut] em frames. O ruído é determinístico: igual ao pré-visualizar e exportar.
 */
data class CameraShake(
    val startId: Long,
    val endId: Long,
    val posAmp: Float,
    val rotAmp: Float,
    val freq: Float = 0.3f,
    val seed: Float = 1f,
    val fadeIn: Float = 3f,
    val fadeOut: Float = 3f,
)

/** Keyframes e tremores da câmera, por id de frame (inserir ou apagar frames não os desloca). */
data class CameraTrack(val keys: Map<Long, CameraKey> = emptyMap(), val shakes: List<CameraShake> = emptyList()) {
    val isEmpty: Boolean get() = keys.isEmpty() && shakes.isEmpty()

    fun withKey(frameId: Long, key: CameraKey): CameraTrack = copy(keys = keys + (frameId to key))

    fun withoutKey(frameId: Long): CameraTrack = copy(keys = keys - frameId, shakes = shakes.filter { it.startId != frameId })

    /** Muda um keyframe que já existe (não cria). */
    fun updateKey(frameId: Long, f: (CameraKey) -> CameraKey): CameraTrack {
        val k = keys[frameId] ?: return this
        return withKey(frameId, f(k))
    }
}

/** Valores do painel da câmera: deslocamento X e Y (px da folha, a partir do centro), rotação (graus) e escala (%). */
enum class CameraField { X, Y, ROTATE, SCALE }

fun CameraKey.read(f: CameraField, sw: Float, sh: Float): Float = when (f) {
    CameraField.X -> cx - sw / 2f
    CameraField.Y -> cy - sh / 2f
    CameraField.ROTATE -> Math.toDegrees(rotation.toDouble()).toFloat()
    CameraField.SCALE -> zoom * 100f
}

fun CameraKey.with(f: CameraField, value: Float, sw: Float, sh: Float): CameraKey = when (f) {
    CameraField.X -> copy(cx = sw / 2f + value)
    CameraField.Y -> copy(cy = sh / 2f + value)
    CameraField.ROTATE -> copy(rotation = Math.toRadians(value.toDouble()).toFloat())
    CameraField.SCALE -> copy(zoom = (value / 100f).coerceIn(0.1f, 20f))
}

/** Resultado de avaliar a câmera num instante: estado final, transformação de saída e enquadramento na folha. */
class CameraEval(val key: CameraKey, val affine: Affine, val corners: List<Point>)

object CameraMath {
    /** Níveis de tremor da interface: nenhum, leve, médio, forte (amplitude em unidades da folha, em radianos). */
    private val shakePos = floatArrayOf(0f, 4f, 10f, 22f)
    private val shakeRot = floatArrayOf(0f, 0.004f, 0.010f, 0.025f)

    private fun indexOf(frameIds: List<Long>): HashMap<Long, Int> {
        val m = HashMap<Long, Int>(frameIds.size * 2)
        for (i in frameIds.indices) m[frameIds[i]] = i
        return m
    }

    /** Keyframes da câmera como lista plana (a posição é o índice do frame), por ordem de frame; ignora os de frames apagados. */
    fun flatKeys(frameIds: List<Long>, track: CameraTrack): FloatArray {
        val list = ArrayList<Float>()
        for (i in frameIds.indices) {
            val k = track.keys[frameIds[i]] ?: continue
            list.add(i.toFloat()); list.add(k.cx); list.add(k.cy); list.add(k.zoom); list.add(k.rotation)
            list.add(k.ease.toFloat()); list.add(k.bx1); list.add(k.by1); list.add(k.bx2); list.add(k.by2)
            list.add(k.turns.toFloat()); list.add(if (k.smooth) 1f else 0f)
        }
        return list.toFloatArray()
    }

    private fun flatShakes(frameIds: List<Long>, track: CameraTrack): FloatArray {
        if (track.shakes.isEmpty()) return FloatArray(0)
        val idx = indexOf(frameIds)
        val list = ArrayList<Float>()
        for (s in track.shakes) {
            val a = idx[s.startId] ?: continue
            val b = idx[s.endId] ?: continue
            list.add(a.toFloat()); list.add(b.toFloat()); list.add(s.posAmp); list.add(s.rotAmp)
            list.add(s.freq); list.add(s.seed); list.add(s.fadeIn); list.add(s.fadeOut)
        }
        return list.toFloatArray()
    }

    /** Câmera na posição [position] da timeline (índice de frame, pode ser fracionário), com keyframes, easing, trajetória, giros e tremores. */
    fun eval(frameIds: List<Long>, track: CameraTrack, position: Float, sw: Float, sh: Float): CameraEval {
        val keys = flatKeys(frameIds, track)
        val shakes = flatShakes(frameIds, track)
        val out = FloatArray(18)
        // fps = 1: a frequência do tremor está em oscilações por frame, então a câmera não depende do fps do projeto.
        NativeCamera.nEval(keys, keys.size / NativeCamera.KEY_STRIDE, shakes, shakes.size / 8, position, 1f, sw, sh, out)
        val key = CameraKey(out[0], out[1], out[2], out[3])
        val corners = if (out.copyOfRange(10, 18).all { it == 0f }) emptyList() else List(4) { Point(out[10 + 2 * it], out[11 + 2 * it]) }
        return CameraEval(key, Affine(out[4], out[5], out[6], out[7], out[8], out[9]), corners)
    }

    /** Só o estado da câmera (ver [eval]). Sem keyframes nem tremores vê a folha inteira. */
    fun at(frameIds: List<Long>, track: CameraTrack, position: Float, sw: Float, sh: Float): CameraKey =
        eval(frameIds, track, position, sw, sh).key

    /** Pontos (x, y, ...) da trajetória do centro entre os keyframes, [perSegment] por troço (vazio com menos de 2 keyframes). */
    fun pathPoints(frameIds: List<Long>, track: CameraTrack, perSegment: Int = 14): FloatArray {
        val keys = flatKeys(frameIds, track)
        return NativeCamera.nPath(keys, keys.size / NativeCamera.KEY_STRIDE, perSegment)
    }

    private fun fromFlat(frameIds: List<Long>, flat: FloatArray, base: CameraTrack): CameraTrack {
        val keys = LinkedHashMap<Long, CameraKey>()
        var i = 0
        while (i + NativeCamera.KEY_STRIDE <= flat.size) {
            val pos = flat[i].toInt()
            if (pos in frameIds.indices) {
                keys[frameIds[pos]] = CameraKey(
                    flat[i + 1], flat[i + 2], flat[i + 3], flat[i + 4], flat[i + 5].toInt(),
                    flat[i + 6], flat[i + 7], flat[i + 8], flat[i + 9], flat[i + 10].toInt(), flat[i + 11] > 0.5f,
                )
            }
            i += NativeCamera.KEY_STRIDE
        }
        // Os keyframes de frames que já não existem mantêm-se como estavam (não fazem parte do cálculo).
        for ((id, k) in base.keys) if (id !in frameIds && id !in keys) keys[id] = k
        return base.copy(keys = keys)
    }

    /** Cria o keyframe de [frameId]; se for o primeiro e não estiver no início, cria também o do primeiro frame com a câmera de base. */
    fun withKeyAtStart(frameIds: List<Long>, track: CameraTrack, frameId: Long, key: CameraKey, sw: Float, sh: Float): CameraTrack {
        var t = track
        if (track.keys.isEmpty() && frameIds.isNotEmpty() && frameIds.first() != frameId) {
            t = t.withKey(frameIds.first(), CameraKey.default(sw, sh))
        }
        return t.withKey(frameId, key)
    }

    /**
     * Depois de gravar (modo Perform): suaviza os keyframes entre [fromId] e [toId] e tira os que a interpolação já reproduz.
     * [smoothing] 0 = fiel, 1..5 = mais suave.
     */
    fun finishRecording(frameIds: List<Long>, track: CameraTrack, fromId: Long, toId: Long, smoothing: Int, sw: Float, sh: Float): CameraTrack {
        val a = frameIds.indexOf(fromId)
        val b = frameIds.indexOf(toId)
        if (a < 0 || b < 0 || b - a < 2) return track
        val lo = a.toFloat()
        val hi = b.toFloat()
        var keys = flatKeys(frameIds, track)
        if (smoothing > 0) keys = NativeCamera.nSmooth(keys, keys.size / NativeCamera.KEY_STRIDE, lo, hi, smoothing)
        val diag = hypot(sw, sh)
        keys = NativeCamera.nSimplify(keys, keys.size / NativeCamera.KEY_STRIDE, lo, hi, max(0.5f, diag * 0.0015f), diag / 2f)
        // Tira os keyframes do intervalo que ficaram de fora, depois põe os que sobraram.
        val inRange = frameIds.subList(a, b + 1).toSet()
        val kept = track.copy(keys = track.keys.filterKeys { it !in inRange })
        return fromFlat(frameIds, keys, kept)
    }

    // ---- tremor ----

    /** Nível do tremor (0 nenhum, 1 leve, 2 médio, 3 forte) que começa no keyframe [frameId]. */
    fun shakeLevel(track: CameraTrack, frameId: Long): Int {
        val s = track.shakes.firstOrNull { it.startId == frameId } ?: return 0
        var best = 1
        for (l in 1..3) if (s.posAmp >= shakePos[l] - 0.01f) best = l
        return best
    }

    /** Passa ao nível seguinte de tremor (nenhum → leve → médio → forte → nenhum) do keyframe [frameId] até ao keyframe seguinte (ou ao fim). */
    fun cycleShake(frameIds: List<Long>, track: CameraTrack, frameId: Long): CameraTrack {
        if (frameId !in track.keys) return track
        val next = (shakeLevel(track, frameId) + 1) % 4
        val rest = track.shakes.filter { it.startId != frameId }
        if (next == 0) return track.copy(shakes = rest)
        val startIdx = frameIds.indexOf(frameId)
        if (startIdx < 0) return track
        val nextKeyIdx = frameIds.indices.firstOrNull { it > startIdx && frameIds[it] in track.keys } ?: frameIds.lastIndex
        if (nextKeyIdx <= startIdx) return track
        val len = (nextKeyIdx - startIdx).toFloat()
        val fade = minOf(3f, len / 3f)
        val shake = CameraShake(frameId, frameIds[nextKeyIdx], shakePos[next], shakeRot[next], 0.3f, (frameId % 97).toFloat(), fade, fade)
        return track.copy(shakes = rest + shake)
    }
}
