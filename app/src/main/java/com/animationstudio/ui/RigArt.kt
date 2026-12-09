package com.animationstudio.ui

import android.graphics.Paint
import android.graphics.PorterDuff
import android.graphics.PorterDuffColorFilter
import androidx.compose.ui.graphics.BlendMode
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.ColorFilter
import androidx.compose.ui.graphics.FilterQuality
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asAndroidBitmap
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.nativeCanvas
import androidx.compose.ui.graphics.toArgb
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.IntSize
import com.animationstudio.domain.BrushStroke
import com.animationstudio.domain.Layer
import com.animationstudio.domain.NativeMesh
import com.animationstudio.domain.NativeRig
import com.animationstudio.domain.Project
import kotlin.math.roundToInt

/**
 * Rastreio do desenho por cima dos ossos, ao vivo e sem destruir nada (como no ToonSquid/Harmony). O personagem existe UMA vez,
 * no frame de "bind" (a pose de repouso); os ossos movem-no ao vivo nos outros frames:
 *  - frame de bind: o desenho tal como foi feito (repouso, sem deformação);
 *  - outro frame em que o layer tem desenho próprio: esse desenho (frame à mão, animação tradicional);
 *  - outro frame vazio: o desenho do bind deformado pela pose dos ossos nesse frame.
 * A deformação é uma grelha de pontos movida pelo motor C++ (pesos + pose, NativeRig.nDeformPoints) sobre a imagem já renderizada
 * do desenho: traços, preenchimentos, borrachas e imagens deformam todos por igual, sem recriar traços. Criar um frame novo nunca
 * apaga o personagem; exportação, onion skin e reprodução passam pelo mesmo caminho (drawFrameLayers).
 */
internal class RigWarp(
    /** Elementos do desenho de bind (identidade estável: serve de chave da imagem em cache). */
    val art: List<BrushStroke>,
    val bindFrameId: Long,
    val cols: Int,
    val rows: Int,
    /** Grelha deformada (x,y por vértice, (cols+1)·(rows+1) vértices); null = sem deformação (desenha-se o bind tal como está). */
    val verts: FloatArray?,
)

internal object RigArt {
    private class Entry(val art: List<BrushStroke>, val rev: Int, val index: Int, val sw: Int, val sh: Int, val fx: Boolean, val warp: RigWarp)

    private val bind = HashMap<Long, Long>()
    private val cache = HashMap<Long, Entry>()

    /** Sobe a cada alteração de ossos, keyframes, pesos, bind ou FX: invalida a cache. */
    @Volatile
    var rev = 0
        private set

    /** Liga/desliga a deformação (FX): desligada, os layers com rig mostram sempre o bind. */
    @Volatile
    var fx = true
        private set

    @Synchronized
    fun touch() {
        rev++
    }

    @Synchronized
    fun setFx(on: Boolean) {
        fx = on
        rev++
    }

    @Synchronized
    fun bindOf(layer: Long): Long? = bind[layer]

    @Synchronized
    fun setBind(layer: Long, frameId: Long) {
        bind[layer] = frameId
        cache.clear()
        rev++
    }

    @Synchronized
    fun clear(layer: Long) {
        bind.remove(layer)
        cache.clear()
        rev++
    }

    /** Limpa tudo ao abrir/fechar um projeto: os ids dos layers repetem-se entre projetos e o estado do motor é global. */
    @Synchronized
    fun clearAll(project: Project?) {
        bind.clear()
        cache.clear()
        fx = true
        if (project != null) for (l in project.layers) {
            NativeRig.nRemoveLayer(l.id)
            NativeMesh.nClear(l.id)
        }
        rev++
    }

    /**
     * Frame do rig correspondente ao frame atual: -1 (repouso) no frame de bind, senão o índice do frame.
     * É o valor que se passa ao motor para desenhar ossos, fazer hit-test e editar poses.
     */
    fun poseIndex(layer: Long, project: Project): Int {
        val b = bindOf(layer)
        return if (b != null && project.currentFrameId == b) -1 else project.currentFrame
    }

    /** Índice (na linha do tempo) do frame de bind, ou -1. */
    fun bindIndex(layer: Long, project: Project): Int {
        val b = bindOf(layer) ?: return -1
        return project.frameIds.indexOf(b)
    }

    /** Para um layer com ossos vindos de um ficheiro sem frame de bind: o primeiro frame com desenho. */
    fun ensureBind(project: Project, layer: Layer) {
        if (bindOf(layer.id) != null || !NativeRig.nHasBones(layer.id)) return
        val first = project.frameIds.firstOrNull { !layer.drawingAt(it)?.strokes.isNullOrEmpty() } ?: project.currentFrameId
        setBind(layer.id, first)
    }

    // ---- persistência: o frame de bind vai numa linha extra a seguir ao texto do motor ----
    fun withBind(layer: Long, engineText: String): String {
        val b = bindOf(layer) ?: return engineText
        return engineText.trimEnd('\n') + "\nBIND $b\n"
    }

    /** Separa o texto guardado em texto do motor e frame de bind (que fica registado). */
    fun splitBind(layer: Long, text: String): String {
        val keep = StringBuilder()
        var found: Long? = null
        for (line in text.split('\n')) {
            if (line.startsWith("BIND ")) found = line.removePrefix("BIND ").trim().toLongOrNull()
            else if (line.isNotEmpty()) keep.append(line).append('\n')
        }
        val f = found
        if (f != null) setBind(layer, f)
        return keep.toString()
    }

    // ---- render ----
    /**
     * Se o [layer] deve mostrar o bind deformado em [frameId], devolve a grelha (em cache); null = desenho normal do frame.
     * [sw]/[sh] = tamanho da folha em unidades.
     */
    fun warpFor(project: Project, layer: Layer, frameId: Long, sw: Int, sh: Int): RigWarp? {
        val b = bindOf(layer.id) ?: return null
        if (frameId == b) return null
        if (!layer.drawingAt(frameId)?.strokes.isNullOrEmpty()) return null
        val art = layer.drawingAt(b)?.strokes
        if (art.isNullOrEmpty() || !NativeRig.nHasBones(layer.id)) return null
        val index = project.frameIds.indexOf(frameId)
        if (index < 0 || sw <= 0 || sh <= 0) return null
        val key = layer.id * 1_000_003L + frameId
        val on = fx
        val r = rev
        val cur = synchronized(this) { cache[key] }
        if (cur != null && cur.art === art && cur.rev == r && cur.index == index && cur.sw == sw && cur.sh == sh && cur.fx == on) return cur.warp
        val cols = (sw / CELL).coerceIn(8, 80)
        val rows = (sh / CELL).coerceIn(8, 80)
        var verts: FloatArray? = null
        if (on) {
            NativeRig.nSetFrames(layer.id, project.frameCount)
            if (NativeRig.nKeyFrames(layer.id, -1).isNotEmpty()) {
                val rest = FloatArray((cols + 1) * (rows + 1) * 2)
                var n = 0
                for (j in 0..rows) for (i in 0..cols) {
                    rest[n++] = sw * i / cols.toFloat()
                    rest[n++] = sh * j / rows.toFloat()
                }
                val d = NativeRig.nDeformPoints(layer.id, index, rest)
                if (d != null && d.size == rest.size) verts = d
            }
        }
        val warp = RigWarp(art, b, cols, rows, verts)
        synchronized(this) {
            if (cache.size > 600) cache.clear()
            cache[key] = Entry(art, r, index, sw, sh, on, warp)
        }
        return warp
    }

    private const val CELL = 28
}

/** Desenha a imagem do bind [bmp] deformada pela grelha de [w] (ou tal como está, se não há deformação). */
internal fun DrawScope.drawWarpedRaster(bmp: ImageBitmap, w: RigWarp, sw: Float, sh: Float, tint: Color?, alpha: Float = 1f) {
    val v = w.verts
    if (v == null) {
        drawImage(
            bmp, srcOffset = IntOffset.Zero, srcSize = IntSize(bmp.width, bmp.height),
            dstOffset = IntOffset.Zero, dstSize = IntSize(sw.roundToInt(), sh.roundToInt()),
            alpha = alpha, colorFilter = if (tint != null) ColorFilter.tint(tint, BlendMode.SrcIn) else null,
            filterQuality = FilterQuality.Medium,
        )
        return
    }
    val paint = Paint(Paint.FILTER_BITMAP_FLAG or Paint.ANTI_ALIAS_FLAG)
    paint.alpha = (alpha.coerceIn(0f, 1f) * 255f).roundToInt()
    paint.isDither = false
    if (tint != null) paint.colorFilter = PorterDuffColorFilter(tint.toArgb(), PorterDuff.Mode.SRC_IN)
    val ab = bmp.asAndroidBitmap()
    if (!ab.hasMipMap()) ab.setHasMipMap(true)
    drawContext.canvas.nativeCanvas.drawBitmapMesh(ab, w.cols, w.rows, v, 0, null, 0, paint)
}
