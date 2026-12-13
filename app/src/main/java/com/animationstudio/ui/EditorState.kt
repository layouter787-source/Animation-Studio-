package com.animationstudio.ui

import androidx.compose.runtime.Stable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableLongStateOf
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.toArgb
import com.animationstudio.domain.Affine
import com.animationstudio.domain.AssistShape
import com.animationstudio.domain.AssistShapes
import com.animationstudio.domain.BrushKind
import com.animationstudio.domain.BrushLibrary
import com.animationstudio.domain.BrushPreset
import com.animationstudio.domain.BrushStroke
import com.animationstudio.domain.Guide
import com.animationstudio.domain.GuideKind
import com.animationstudio.domain.History
import com.animationstudio.domain.ImageData
import com.animationstudio.domain.LayerKind
import com.animationstudio.domain.PlayMode
import com.animationstudio.domain.Point
import com.animationstudio.domain.Project
import com.animationstudio.domain.QuadTransform
import com.animationstudio.domain.StrokeSmoothing
import com.animationstudio.domain.ViewTransform

internal enum class Tool { BRUSH, ERASER, BUCKET, LASSO }

internal enum class LassoShape { FREE, RECT, ELLIPSE }

@Stable
internal class EditorState(initial: Project) {
    var project by mutableStateOf(initial)
    var history by mutableStateOf(History<Project>())
    var activeLayerId by mutableLongStateOf(initial.layers.lastOrNull { it.kind == LayerKind.DRAWING }?.id ?: initial.layers.last().id)

    private var viewState by mutableStateOf(ViewTransform())

    /** Vista (zoom, rotação, posição). Cada mudança é também publicada em [StudioRender.view] para o desenho. */
    var view: ViewTransform
        get() = viewState
        set(v) {
            viewState = v
            StudioRender.view = v
        }
    var fitted = false

    var tool by mutableStateOf(Tool.BRUSH)
    var colorArgb by mutableIntStateOf(0xFF111111.toInt())
    val recentColors = mutableStateListOf<Int>()

    var brushPresetId by mutableStateOf("ink_g")
    var brushSize by mutableFloatStateOf(6f)
    var brushOpacity by mutableFloatStateOf(1f)
    var eraserPresetId by mutableStateOf("eraser_hard")
    var eraserSize by mutableFloatStateOf(24f)
    var eraserOpacity by mutableFloatStateOf(1f)
    var stabilizer by mutableFloatStateOf(0.25f)
    /** Suavização do traço em percentagem (0..1), aplicada aos pontos do traço. */
    var smoothing by mutableFloatStateOf(0.4f)
    /**
     * 0 = normal, 1 = "dentro" (só pinta onde já existe tinta), 2 = "por trás" (só pinta por trás do que existe).
     * Volta sempre a 0 ao trocar de ferramenta ou de pincel: em "dentro" o pincel não pinta numa zona apagada.
     */
    var drawMode by mutableIntStateOf(0)

    var bucketGap by mutableIntStateOf(8)
    var bucketGrow by mutableIntStateOf(2)

    var onionOn by mutableStateOf(true)
    var onionBefore by mutableIntStateOf(1)
    var onionAfter by mutableIntStateOf(1)

    var gridType by mutableStateOf(GridType.NONE)
    var gridCell by mutableFloatStateOf(64f)

    var penOnly by mutableStateOf(false)
    var palmReject by mutableStateOf(true)
    var timelineBottom by mutableStateOf(false)
    var toolsRight by mutableStateOf(false)

    private var playingState by mutableStateOf(false)
    var playing: Boolean
        get() = playingState
        set(v) { playingState = v; StudioRender.playing = v }
    var playMode by mutableStateOf(PlayMode.LOOP)
    var clip by mutableStateOf<Map<Long, List<BrushStroke>>?>(null)

    /**
     * Seleção horizontal de frames SÓ numa camada (nula = modo desligado): arrastar sobre os frames dessa camada seleciona-os
     * (e a cópia fica feita); arrastar a faixa cola a cópia, pela mesma ordem, noutro sítio da mesma camada. A seleção pertence à
     * camada que estava ativa quando começou ([frameSelLayer]).
     */
    private var frameSelState by mutableStateOf<IntRange?>(null)
    var frameSelLayer: Long = -1L
        private set
    var frameSel: IntRange?
        get() = frameSelState
        set(v) {
            if (v != null && frameSelState == null) frameSelLayer = activeLayerId
            if (v == null) frameSelLayer = -1L
            frameSelState = v
        }
    val activePoints = mutableStateListOf<Point>()

    // ---- réguas e ferramentas de apoio (geometria em C++: ver studio_guides.hpp) ----
    /** Ferramenta de apoio ativa (linha, retângulo, quadrado, elipse, círculo); null = traço livre. O arrasto gera a forma. */
    var assistShape by mutableStateOf<AssistShape?>(null)
    /** Régua de guia (reta, elipse ou retângulo), em coordenadas da folha; null = sem régua. */
    var guide by mutableStateOf<Guide?>(null)
    /** Com régua: o traço segue o contorno dela; desligado (bloqueio) o traço é livre. */
    var guideSnap by mutableStateOf(true)
    /** Régua de simetria (eixo ou radial), em coordenadas da folha; as cópias espelhadas são criadas ao levantar a caneta. */
    var mirrorGuide by mutableStateOf<Guide?>(null)
    private var assistStart: Point? = null
    private var liveT0 = 0L
    private val assistActive: Boolean get() = assistShape != null && isInkTool
    var busyFill by mutableStateOf(false)

    // ---- traço ao vivo na GPU (studio_gl.cpp; ver GpuInk.kt) ----
    /** Interruptor (menu): desenhar o traço ao vivo na GPU. Desligado, tudo volta ao caminho antigo. */
    var gpuInk by mutableStateOf(true)
    /** Verdadeiro enquanto a GPU mostra o traço em curso: o Compose não o desenha (nem se redesenha a cada ponto). */
    var gpuLiveOn by mutableStateOf(false)
    /** A caneta levantou: a camada da GPU limpa-se quando o Compose já desenhou o traço acabado. */
    var gpuEndPending by mutableStateOf(false)
    internal val gpu = GpuLive(this)

    // ---- laço: seleção flutuante em píxeis ----
    var lassoShape by mutableStateOf(LassoShape.FREE)
    var floating by mutableStateOf<ImageData?>(null)
    /** Transformação em perspetiva: 4 cantos (TL, TR, BR, BL) da seleção; null = transformação normal. */
    var quad by mutableStateOf<List<Point>?>(null)
    /** Pivô da rotação na perspetiva; null = interseção das diagonais. */
    var pivot by mutableStateOf<Point?>(null)
    private var floatOrigin: ImageData? = null
    private var floatLayerId = -1L
    var clipImage by mutableStateOf<ImageData?>(null)
    var busyLift by mutableStateOf(false)

    val isInkTool: Boolean get() = tool == Tool.BRUSH || tool == Tool.ERASER
    val currentSize: Float get() = if (tool == Tool.ERASER) eraserSize else brushSize

    fun presetIdOf(t: Tool): String = if (t == Tool.ERASER) eraserPresetId else brushPresetId

    fun kindOf(t: Tool): BrushKind = if (t == Tool.ERASER) BrushKind.ERASER else BrushKind.BRUSH

    /** Escolhe uma predefinição e adota o tamanho e a opacidade que ela recomenda. */
    fun applyPreset(p: BrushPreset) {
        if (p.kind == BrushKind.ERASER) {
            eraserPresetId = p.id
            eraserSize = p.defaultSize
            eraserOpacity = p.defaultOpacity
        } else {
            brushPresetId = p.id
            brushSize = p.defaultSize
            brushOpacity = p.defaultOpacity
            drawMode = 0
        }
    }

    /** Cor do traço em curso: opacidade do pincel × alfa da cor; a borracha usa preto com a sua opacidade. */
    fun strokeColorArgb(): Int =
        if (tool == Tool.ERASER) Color.Black.copy(alpha = eraserOpacity).toArgb()
        else Color(colorArgb).let { it.copy(alpha = it.alpha * brushOpacity) }.toArgb()

    fun makeStroke(points: List<Point>): BrushStroke {
        val p = BrushLibrary.byId(presetIdOf(tool))
        val erase = tool == Tool.ERASER
        // Pincéis da AnimBrush: o motor já pintou ao vivo exatamente estes pontos; sem suavização a posteriori o traço
        // final fica igual ao que se viu (a estabilização, que é causal, continua a valer).
        val smooth = if (assistActive || AnimBrushes.find(p.id) != null) points else StrokeSmoothing.smooth(points, smoothing)
        return BrushStroke(smooth, strokeColorArgb(), currentSize, erase, null, p.taper, p.hardness, p.id, if (erase) 0 else drawMode)
    }

    fun edit(change: (Project) -> Project) {
        if (playing) return
        val next = change(project)
        if (next !== project) {
            history = history.record(project)
            project = next
        }
    }

    fun selectTool(t: Tool) {
        if (tool == t) return
        commitFloating()
        activePoints.clear()
        AnimBrushLive.cancel()
        tool = t
        drawMode = 0
    }

    // ---- traço ao vivo do motor C++ (pincéis da AnimBrush) ----

    /** Primeiro ponto do traço: abre a sessão do motor, se o pincel atual é da AnimBrush. [sw] x [sh] = tamanho da folha. */
    fun liveBegin(p0: Point, tMs: Long, sw: Float, sh: Float) {
        if (!isInkTool) return
        val p = snapToGuide(p0)
        if (p !== p0 && activePoints.isNotEmpty()) activePoints[0] = p
        assistStart = p
        liveT0 = tMs
        gpu.begin(sw, sh)
        if (assistActive) return  // a forma é gerada na hora a partir do arrasto: sem o motor ao vivo
        val abId = AnimBrushes.find(presetIdOf(tool)) ?: return
        AnimBrushLive.begin(
            abId, sw, sh, kotlin.math.max(0.3f, currentSize / 2f), strokeColorArgb(), p.x.toBits() * 31 + p.y.toBits(),
            tool == Tool.ERASER, p.x, p.y, p.p, tMs,
        )
    }

    /** Ponto novo do traço, com o instante real do evento da caneta. */
    fun liveMove(p0: Point, tMs: Long) {
        val start = assistStart
        val shape = assistShape
        if (assistActive && start != null && shape != null) {
            // Ferramenta de apoio: o traço é o contorno da forma entre o ponto inicial e o atual.
            val o = AssistShapes.outline(shape, start.x, start.y, p0.x, p0.y, 3f / view.scale)
            val pr = p0.p
            activePoints.clear()
            activePoints.addAll(List(o.size / 2) { Point(o[2 * it], o[2 * it + 1], pr) })
            gpu.moved()
            return
        }
        var p = snapToGuide(p0)
        // Sem estabilizador os pontos chegam sem tempo: a velocidade (que decide o comprimento das pontas) vem do instante do evento.
        if (p.t == 0f && tMs > liveT0) p = p.copy(t = (tMs - liveT0).toFloat())
        if (p !== p0 && activePoints.isNotEmpty()) activePoints[activePoints.size - 1] = p
        if (AnimBrushLive.isActive) AnimBrushLive.move(p.x, p.y, p.p, tMs)
        gpu.moved()
    }

    /** Com régua e o traço a segui-la: ponto mais próximo do contorno dela (C++). */
    private fun snapToGuide(p: Point): Point {
        val g = guide ?: return p
        if (!guideSnap || assistShape != null) return p
        val r = g.snap(p.x, p.y)
        return p.copy(x = r[0], y = r[1])
    }

    fun liveCancel() {
        AnimBrushLive.cancel()
        gpu.cancel()
    }

    fun commitStroke() {
        gpu.commit()
        val pts = activePoints.toList()
        activePoints.clear()
        val liveImg = AnimBrushLive.end()
        if (pts.isEmpty() || playing || !isInkTool) return
        val layer = project.layers.firstOrNull { it.id == activeLayerId } ?: return
        if (!layer.visible) return
        val stroke = makeStroke(pts)
        if (liveImg != null) {
            // O desenho que o motor calculou ao vivo passa a ser o do traço: fica igual ao que se viu.
            val abId = AnimBrushes.find(stroke.brush)
            if (abId != null) attachAbRender(stroke, MyPaintBrushes.dabsWithImage(abId, stroke, liveImg))
        }
        // Simetria: cópias espelhadas do traço já pronto (mesma largura, cor e pincel), na mesma edição (um só desfazer).
        val mg = mirrorGuide
        val copies = if (mg != null && mg.kind == GuideKind.MIRROR) mirrorStrokes(mg, stroke) else emptyList()
        edit { pr -> copies.fold(pr.addStroke(activeLayerId, stroke)) { acc, c -> acc.addStroke(activeLayerId, c) } }
    }

    private fun mirrorStrokes(mg: Guide, s: BrushStroke): List<BrushStroke> {
        val n = s.points.size
        if (n == 0) return emptyList()
        val xy = FloatArray(n * 2)
        for (i in 0 until n) { xy[2 * i] = s.points[i].x; xy[2 * i + 1] = s.points[i].y }
        val m = mg.mirror(xy, n)
        val copies = m.size / (2 * n)
        return List(copies) { k -> s.copy(points = List(n) { i -> s.points[i].copy(x = m[(k * n + i) * 2], y = m[(k * n + i) * 2 + 1]) }) }
    }

    // ---- seleção flutuante ----

    fun beginFloating(img: ImageData, layerId: Long) {
        floating = img
        floatOrigin = img
        floatLayerId = layerId
        quad = null
        pivot = null
    }

    /** A imagem flutuante tal como está (com a perspetiva aplicada, se estiver ativa). */
    private fun bakedFloating(): ImageData? {
        val f = floating ?: return null
        val q = quad
        return if (q != null) bakeQuad(f, q) else f
    }

    /** Liga/desliga a transformação em perspetiva; ao desligar, a deformação fica aplicada à seleção. */
    fun togglePerspective() {
        val f = floating ?: return
        val q = quad
        if (q == null) {
            quad = f.corners()
            pivot = null
        } else {
            floating = bakeQuad(f, q)
            quad = null
            pivot = null
        }
    }

    /** Fixa a seleção na camada de onde saiu (um passo no histórico). */
    fun commitFloating() {
        val f = ensurePng(bakedFloating() ?: return)
        val lid = floatLayerId
        floating = null
        floatOrigin = null
        quad = null
        pivot = null
        edit { it.addStroke(lid, BrushStroke(emptyList(), 0, 0f, image = f)) }
    }

    fun discardFloating() {
        floating = null
        floatOrigin = null
        quad = null
        pivot = null
    }

    fun flipFloatingH() {
        val q = quad
        if (q != null) {
            val cx = QuadTransform.centroid(q).x
            quad = q.map { Point(2f * cx - it.x, it.y) }
            return
        }
        val f = floating ?: return
        floating = f.transformed(Affine.flipH(f.bounds().cx))
    }

    fun flipFloatingV() {
        val q = quad
        if (q != null) {
            val cy = QuadTransform.centroid(q).y
            quad = q.map { Point(it.x, 2f * cy - it.y) }
            return
        }
        val f = floating ?: return
        floating = f.transformed(Affine.flipV(f.bounds().cy))
    }

    fun rotateFloating(deg: Float) {
        val rad = Math.toRadians(deg.toDouble()).toFloat()
        val q = quad
        if (q != null) {
            quad = QuadTransform.rotate(q, pivot ?: QuadTransform.centroid(q), rad)
            return
        }
        val f = floating ?: return
        val b = f.bounds()
        floating = f.transformed(Affine.around(Point(b.cx, b.cy), 1f, rad, 0f, 0f))
    }

    fun resetFloating() {
        floating = floatOrigin
        val o = floatOrigin
        if (quad != null && o != null) quad = o.corners()
        pivot = null
    }

    fun copyFloating() {
        clipImage = bakedFloating()
    }

    fun cutFloating() {
        clipImage = bakedFloating()
        discardFloating()
    }

    /** Fixa a seleção e deixa uma cópia flutuante no mesmo sítio, pronta a mover. */
    fun duplicateFloating() {
        if (quad != null) togglePerspective()
        val f = floating ?: return
        val lid = floatLayerId
        commitFloating()
        floating = f
        floatOrigin = f
        floatLayerId = lid
    }

    fun pasteClip(center: Point) {
        val c = clipImage ?: return
        commitFloating()
        val b = c.bounds()
        val moved = c.transformed(Affine.translate(center.x - b.cx, center.y - b.cy))
        floating = moved
        floatOrigin = moved
        floatLayerId = activeLayerId
        quad = null
        pivot = null
    }

    // ---- histórico e navegação ----

    fun undo() {
        if (playing) return
        discardFloating()
        val r = history.undo(project) ?: return
        project = r.first
        history = r.second
        fixActiveLayer()
    }

    fun redo() {
        if (playing) return
        discardFloating()
        val r = history.redo(project) ?: return
        project = r.first
        history = r.second
        fixActiveLayer()
    }

    private fun fixActiveLayer() {
        if (project.layers.none { it.id == activeLayerId }) activeLayerId = project.layers.last().id
    }

    fun go(delta: Int) {
        if (playing) return
        commitFloating()
        project = project.select(project.currentFrame + delta)
    }

    fun selectFrame(i: Int) {
        if (playing) return
        commitFloating()
        project = project.select(i)
    }

    fun addLayer(kind: LayerKind) {
        if (playing) return
        val newId = project.nextId
        edit { it.addLayer(kind) }
        activeLayerId = newId
    }

    fun duplicateLayer(id: Long) {
        if (playing) return
        val newId = project.nextId
        edit { it.duplicateLayer(id) }
        activeLayerId = newId
    }

    fun deleteLayer(id: Long) {
        edit { it.deleteLayer(id) }
        fixActiveLayer()
    }

    fun togglePlay() {
        if (playing) { playing = false; return }
        if (project.frameCount < 2) return
        commitFloating()
        if (playMode == PlayMode.ONCE && project.currentFrame == project.frameCount - 1) project = project.select(0)
        playing = true
    }
}
