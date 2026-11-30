package com.animationstudio.ui

import android.graphics.SurfaceTexture
import android.view.Choreographer
import android.view.Surface
import android.view.TextureView
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.withFrameNanos
import androidx.compose.ui.Modifier
import androidx.compose.ui.viewinterop.AndroidView
import com.animationstudio.domain.BrushDynamics
import com.animationstudio.domain.BrushLibrary
import com.animationstudio.domain.BrushStroke
import com.animationstudio.domain.Stamp
import com.animationstudio.domain.StampGeometry
import com.animationstudio.domain.StampShape
import com.animationstudio.domain.ViewTransform
import kotlin.math.ceil
import kotlin.math.cos
import kotlin.math.hypot
import kotlin.math.max
import kotlin.math.min
import kotlin.math.sin

/** Ponte para o motor da GPU em C++ (studio_gl.cpp). Todas as chamadas voltam logo: o trabalho corre noutro fio de execução. */
internal object GpuInkNative {
    init { System.loadLibrary("animation_engine") }
    @JvmStatic external fun nCreate(): Long
    @JvmStatic external fun nDestroy(h: Long)
    @JvmStatic external fun nReady(h: Long): Boolean
    @JvmStatic external fun nSurface(h: Long, surface: Surface?, w: Int, hgt: Int)
    @JvmStatic external fun nSheet(h: Long, w: Float, hgt: Float)
    @JvmStatic external fun nView(h: Long, a: Float, b: Float, c: Float, d: Float, tx: Float, ty: Float)
    @JvmStatic external fun nBegin(
        h: Long, r: Float, g: Float, b: Float, alpha: Float, kind: Int, hardness: Float, flow: Float, bristle: Float,
        variant: Int, grain: Float, tex: FloatArray?,
    )
    @JvmStatic external fun nDabs(h: Long, stable: FloatArray, ns: Int, tail: FloatArray, nt: Int)
    @JvmStatic external fun nEnd(h: Long)
}

/** O que a GPU precisa de saber de um traço para o pintar ao vivo (os toques e como cada um se desenha). */
internal class GpuSpec(
    val dabs: List<Stamp>, val kind: Int, val hardness: Float, val flow: Float, val bristle: Float, val variant: Int,
    val grain: Float, val tex: FloatArray?, val argb: Int,
)

/**
 * Toques do traço (lápis, cerdas, suaves): os mesmos que o desenho normal calcula em Render.kt (buildInk). Nulo se o pincel
 * não é de toques ou não se sabe desenhar na GPU (borracha, modos "atrás/dentro", pincéis importados, AnimBrush, libmypaint,
 * carimbos): esses ficam no caminho antigo.
 */
internal fun gpuSpec(s: BrushStroke): GpuSpec? {
    if (s.erase || s.mode != 0 || s.image != null || s.fill != null || s.points.size < 2 || s.brush.isEmpty()) return null
    if (AnimBrushes.find(s.brush) != null || CustomBrushes.find(s.brush) != null || MyPaintBrushes.find(s.brush) != null) return null
    val preset = BrushLibrary.byIdOrNull(s.brush) ?: return null
    if (preset.stamp != StampShape.NONE) return null
    val seed = run {
        val first = s.points.first()
        ((first.x * 131f).toInt() * 31 + (first.y * 131f).toInt()).toLong()
    }
    val br = BrushDynamics.bristle(preset)
    val pen = BrushDynamics.pencil(preset)
    val dabs: List<Stamp>
    val hardness: Float
    val flow: Float
    var bristle = 0f
    var variant = 0
    when {
        br > 0f -> {
            variant = (((seed % 6L) + 6L) % 6L).toInt()
            dabs = StampGeometry.dabs(s.points, s.width, 0f, 0.06f)
            hardness = 0.5f; flow = 0.7f; bristle = br
        }
        pen != null -> {
            dabs = StampGeometry.penDabs(s.points, s.width, pen.spacing, pen.fade, 0.25f, pen.jitter, seed.toInt())
            hardness = pen.hardness; flow = pen.flow
        }
        preset.soft -> {
            val spacing = 0.08f
            flow = 1f - Math.pow(0.05, spacing.toDouble()).toFloat()
            val dabTaper = if (StudioRender.taperEnds) s.taper * 0.4f else 0f
            dabs = StampGeometry.dabs(s.points, s.width, dabTaper, spacing)
            hardness = s.hardness.coerceIn(0f, 1f)
        }
        else -> return null
    }
    if (dabs.isEmpty()) return null
    val grain = preset.grain
    val tex = if (grain > 0f) GrainTextures.get(preset.texture) else null
    return GpuSpec(dabs, if (br > 0f) 1 else 0, hardness, flow, bristle, variant, grain, tex, s.colorArgb)
}

/** Sessão única do motor da GPU (há um editor de cada vez). Sem superfície ou com erro, [ready] é falso e nada se faz. */
internal object GpuInk {
    private var h = 0L
    private var sheetW = 0f
    private var sheetH = 0f
    private var broken = false

    private fun handle(): Long {
        if (broken) return 0L
        if (h == 0L) {
            try { h = GpuInkNative.nCreate() } catch (e: Throwable) { broken = true; return 0L }
        }
        return h
    }

    val ready: Boolean
        get() {
            val x = handle()
            if (x == 0L) return false
            return try { GpuInkNative.nReady(x) } catch (e: Throwable) { broken = true; false }
        }

    fun attach(surface: Surface?, w: Int, hgt: Int) {
        val x = handle()
        if (x == 0L) return
        try { GpuInkNative.nSurface(x, surface, w, hgt) } catch (e: Throwable) { broken = true }
    }

    /** Novo traço: limpa as texturas, fixa a cor, o pincel e a vista. */
    fun begin(spec: GpuSpec, view: ViewTransform, sw: Float, sh: Float) {
        val x = handle()
        if (x == 0L) return
        try {
            if (sw != sheetW || sh != sheetH) { sheetW = sw; sheetH = sh; GpuInkNative.nSheet(x, sw, sh) }
            val rad = Math.toRadians(view.rotationDegrees.toDouble())
            val c = cos(rad).toFloat() * view.scale
            val s = sin(rad).toFloat() * view.scale
            GpuInkNative.nView(x, c, s, -s, c, view.tx, view.ty)
            val a = (spec.argb ushr 24 and 0xFF) / 255f
            val r = (spec.argb shr 16 and 0xFF) / 255f
            val g = (spec.argb shr 8 and 0xFF) / 255f
            val b = (spec.argb and 0xFF) / 255f
            GpuInkNative.nBegin(x, r, g, b, a, spec.kind, spec.hardness, spec.flow, spec.bristle, spec.variant, spec.grain, spec.tex)
        } catch (e: Throwable) { broken = true }
    }

    /** Toques estáveis [from, stable) a acrescentar, e os da ponta [stable, size), que se refazem a cada vez. */
    fun dabs(all: List<Stamp>, from: Int, stable: Int) {
        val x = handle()
        if (x == 0L) return
        try {
            val ns = (stable - from).coerceAtLeast(0)
            val nt = (all.size - stable).coerceAtLeast(0)
            val sArr = FloatArray(ns * 5)
            for (i in 0 until ns) put(sArr, i, all[from + i])
            val tArr = FloatArray(nt * 5)
            for (i in 0 until nt) put(tArr, i, all[stable + i])
            GpuInkNative.nDabs(x, sArr, ns, tArr, nt)
        } catch (e: Throwable) { broken = true }
    }

    private fun put(a: FloatArray, i: Int, d: Stamp) {
        a[5 * i] = d.x; a[5 * i + 1] = d.y; a[5 * i + 2] = d.size; a[5 * i + 3] = d.rotation; a[5 * i + 4] = d.alpha
    }

    fun end() {
        val x = h
        if (x == 0L) return
        try { GpuInkNative.nEnd(x) } catch (e: Throwable) { broken = true }
    }

    fun release() {
        val x = h
        h = 0L
        sheetW = 0f
        sheetH = 0f
        if (x != 0L) try { GpuInkNative.nDestroy(x) } catch (e: Throwable) { /* nada */ }
    }
}

/**
 * Camada da GPU por cima da folha (transparente). Fica ENTRE as camadas desenhadas e a camada de toque, para nunca apanhar
 * toques. Quando a caneta levanta, o traço acabado já está desenhado pelo Compose; só então se limpa a camada.
 */
@Composable
internal fun GpuInkLayer(st: EditorState, modifier: Modifier = Modifier.fillMaxSize()) {
    DisposableEffect(Unit) { onDispose { GpuInk.attach(null, 0, 0); GpuInk.release() } }
    LaunchedEffect(st.gpuEndPending) {
        if (st.gpuEndPending) {
            withFrameNanos { }
            withFrameNanos { }
            if (st.gpuEndPending) {
                GpuInk.end()
                st.gpuLiveOn = false
                st.gpuEndPending = false
            }
        }
    }
    AndroidView(
        factory = { ctx ->
            TextureView(ctx).apply {
                isOpaque = false
                isClickable = false
                isFocusable = false
                surfaceTextureListener = object : TextureView.SurfaceTextureListener {
                    private var surface: Surface? = null
                    override fun onSurfaceTextureAvailable(t: SurfaceTexture, w: Int, h: Int) {
                        val s = Surface(t)
                        surface = s
                        GpuInk.attach(s, w, h)
                    }
                    override fun onSurfaceTextureSizeChanged(t: SurfaceTexture, w: Int, h: Int) {
                        surface?.let { GpuInk.attach(it, w, h) }
                    }
                    override fun onSurfaceTextureDestroyed(t: SurfaceTexture): Boolean {
                        GpuInk.attach(null, 0, 0)
                        surface?.release()
                        surface = null
                        return true
                    }
                    override fun onSurfaceTextureUpdated(t: SurfaceTexture) {}
                }
            }
        },
        modifier = modifier,
    )
}

/**
 * Ligação entre o traço em curso do editor e a GPU. A cada imagem do ecrã (Choreographer, não a cada ponto) refaz os toques do
 * traço, vê quantos são iguais aos da vez anterior (esses já estão assentes na GPU, só se acrescentam os novos) e envia os toques
 * da ponta, que ainda mudam. Se algo não é suportado (borracha, outro tipo de pincel) ou a GPU não está pronta, não faz nada e o
 * desenho normal do Compose continua a mostrar o traço.
 */
internal class GpuLive(private val st: EditorState) {
    private var sw = 0f
    private var sh = 0f
    private var stroking = false
    private var prev: List<Stamp>? = null
    private var stamped = 0
    private var scheduled = false
    private val frame = Choreographer.FrameCallback { scheduled = false; update() }

    fun begin(w: Float, h: Float) {
        sw = w
        sh = h
        stroking = false
        prev = null
        stamped = 0
    }

    fun moved() {
        if (!st.gpuInk || scheduled) return
        scheduled = true
        Choreographer.getInstance().postFrameCallback(frame)
    }

    /** Traço abortado (dois dedos, troca de ferramenta): a camada da GPU limpa-se logo. */
    fun cancel() {
        if (scheduled) { Choreographer.getInstance().removeFrameCallback(frame); scheduled = false }
        if (st.gpuLiveOn) { GpuInk.end(); st.gpuLiveOn = false }
        st.gpuEndPending = false
        stroking = false
        prev = null
    }

    /** A caneta levantou: última atualização com os pontos todos; a camada só se limpa depois de o Compose desenhar o traço acabado. */
    fun commit() {
        if (scheduled) { Choreographer.getInstance().removeFrameCallback(frame); scheduled = false }
        if (st.gpuInk) update()
        if (st.gpuLiveOn) st.gpuEndPending = true
        stroking = false
        prev = null
    }

    private fun same(a: Stamp, b: Stamp) = a.x == b.x && a.y == b.y && a.size == b.size && a.rotation == b.rotation && a.alpha == b.alpha

    private fun update() {
        if (!st.gpuInk || st.playing || !st.isInkTool) return
        val layer = st.project.layers.firstOrNull { it.id == st.activeLayerId }
        if (layer == null || !layer.visible) return
        if (!GpuInk.ready) return
        val pts = st.activePoints.toList()
        if (pts.size < 2) return
        val stroke = st.makeStroke(pts)
        val spec = gpuSpec(stroke)
        if (spec == null) {
            if (st.gpuLiveOn) { GpuInk.end(); st.gpuLiveOn = false }
            stroking = false
            return
        }
        val dabs = spec.dabs
        if (!stroking) {
            GpuInk.begin(spec, st.view, sw, sh)
            stroking = true
            stamped = 0
            prev = null
            st.gpuEndPending = false
        }
        st.gpuLiveOn = true
        val p = prev
        var k = 0
        if (p != null) {
            val m = min(p.size, dabs.size)
            while (k < m && same(dabs[k], p[k])) k++
        }
        val spacing = if (dabs.size > 1) max(0.3f, hypot(dabs.last().x - dabs.first().x, dabs.last().y - dabs.first().y) / (dabs.size - 1)) else 1f
        val tail = ceil((6f * stroke.width + 40f) / spacing).toInt().coerceIn(8, 600)
        val stable = min(max(0, dabs.size - tail), k)
        if (stable < stamped) {
            // Os toques já assentes mudaram (suavização que alterou o início): recomeça o traço na GPU.
            GpuInk.begin(spec, st.view, sw, sh)
            stamped = 0
        }
        GpuInk.dabs(dabs, stamped, stable)
        stamped = stable
        prev = dabs
    }
}
