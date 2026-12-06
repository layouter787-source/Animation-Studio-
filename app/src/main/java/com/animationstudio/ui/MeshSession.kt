package com.animationstudio.ui

import android.graphics.Bitmap
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.calculateCentroid
import androidx.compose.foundation.gestures.calculatePan
import androidx.compose.foundation.gestures.calculateZoom
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Slider
import androidx.compose.material3.SliderDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.Stable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateMapOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.isSpecified
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.asAndroidBitmap
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.input.pointer.AwaitPointerEventScope
import androidx.compose.ui.input.pointer.PointerInputChange
import androidx.compose.ui.input.pointer.positionChanged
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.animationstudio.domain.Affine
import com.animationstudio.domain.BrushStroke
import com.animationstudio.domain.ImageData
import com.animationstudio.domain.ImageSource
import com.animationstudio.domain.LayerKind
import com.animationstudio.domain.NativeMesh
import com.animationstudio.domain.NativeRig
import com.animationstudio.domain.Point
import com.animationstudio.domain.RigMode
import java.io.ByteArrayOutputStream
import kotlin.math.hypot
import kotlin.math.max
import kotlin.math.sqrt
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

/** Ferramentas da malha: desenhar o contorno à mão, esfumar (arrastar pontos) e cortar. "Gerar malha" é uma ação do painel. */
internal enum class MeshTool { DRAW, SMUDGE, CUT }

private const val TRANSIENT_PNG = 8

/** PNG de marcação (8 bytes): distingue imagens provisórias entre si; o PNG verdadeiro só se cria ao fixar ([ensurePng]). */
private fun transientPng(n: Int): ByteArray = ByteArray(TRANSIENT_PNG) { i -> (n shr (i * 4)).toByte() }

/** Se a imagem é provisória (da malha, só com o bitmap em cache), cria o PNG verdadeiro; senão devolve-a tal como está. */
internal fun ensurePng(img: ImageData): ImageData {
    val s = img.source
    if (s.png.size > TRANSIENT_PNG) return img
    val bmp = (s.cache as? ImageBitmap)?.asAndroidBitmap() ?: return img
    val out = ByteArrayOutputStream()
    bmp.compress(Bitmap.CompressFormat.PNG, 100, out)
    val real = ImageSource(out.toByteArray(), s.w, s.h)
    real.cache = s.cache
    return ImageData(real, img.m)
}

private class MeshPrep(val px: IntArray, val mw: Int, val mh: Int, val k: Int, val eraser: BrushStroke)

/**
 * Sessão da ferramenta Mesh (Draw / Generate / Smudge / Cut). O desenho do frame é levantado como imagem flutuante (como no
 * laço) e deformado por uma malha de triângulos; toda a geometria e a deformação são do motor C++ (NativeMesh). Aqui só há
 * estado de interface, toques e a imagem provisória que o canvas já sabe desenhar. "Aplicar" fixa a deformação no frame.
 */
@Stable
internal class MeshSession {
    var active by mutableStateOf(false)
    var busy by mutableStateOf(false)
    var tool by mutableStateOf(MeshTool.SMUDGE)
    /** "Point Spacing", em unidades da folha. */
    var spacing by mutableFloatStateOf(28f)
    var radius by mutableFloatStateOf(70f)
    var strength by mutableFloatStateOf(0.7f)
    var hasMesh by mutableStateOf(false)
    /** Muda a cada alteração da malha: o desenho da sobreposição lê-o para se refazer. */
    var version by mutableIntStateOf(0)
    var cursor by mutableStateOf<Point?>(null)
    val trail = mutableStateListOf<Point>()
    var pts = FloatArray(0)
        private set
    var tris = IntArray(0)
        private set
    var k = 1
        private set
    /** Índice do frame em que a sessão começou: se o frame mudar, a sessão é cancelada nesse frame. */
    var frameIndex = -1
        private set

    private var key = 0L
    private var src = IntArray(0)
    private var mw = 0
    private var mh = 0
    private var sheetW = 0
    private var sheetH = 0
    private var original: ImageData? = null
    private var st: EditorState? = null
    private var scope: CoroutineScope? = null
    private var rendering = false
    private var again = false
    private var counter = 0
    private var autoPose = false
    private var toaster: ((String) -> Unit)? = null

    // ---- entrada e saída ----

    /** Levanta o desenho da camada ativa (frame atual) e abre a malha, já gerada com o espaçamento atual. */
    fun begin(state: EditorState, sc: CoroutineScope, sw: Int, sh: Int, quick: Boolean = false, toast: (String) -> Unit) {
        if (active || busy) return
        val layer = state.project.layers.firstOrNull { it.id == state.activeLayerId }
        if (layer == null || !layer.visible || layer.kind != LayerKind.DRAWING) {
            toast("Escolha uma camada de desenho visível")
            return
        }
        state.commitFloating()
        val snapshot = state.project
        val lid = state.activeLayerId
        busy = true
        sc.launch {
            val prep = try {
                withContext(Dispatchers.Default) { prepare(snapshot, lid, sw, sh) }
            } catch (e: CancellationException) {
                busy = false
                throw e
            } catch (e: Throwable) {
                null
            }
            if (prep == null) {
                busy = false
                toast("Nada para deformar nesta camada")
                return@launch
            }
            if (state.project.currentFrameId != snapshot.currentFrameId) {
                busy = false
                return@launch
            }
            st = state
            scope = sc
            frameIndex = snapshot.currentFrame
            sheetW = sw
            sheetH = sh
            key = lid
            src = prep.px
            mw = prep.mw
            mh = prep.mh
            k = prep.k
            val img = makeImage(prep.px, prep.mw, prep.mh, prep.k)
            original = img
            state.edit { it.addStroke(lid, prep.eraser) }
            state.beginFloating(img, lid)
            NativeMesh.nClear(key)
            toaster = toast
            autoPose = quick
            active = true
            tool = MeshTool.SMUDGE
            hasMesh = false
            trail.clear()
            busy = false
            generate(sw, sh)
        }
    }

    /** Fixa a deformação no frame (um passo no histórico) e fecha a sessão. */
    fun apply() {
        val state = st ?: return
        if (!active) return
        if (state.floating == null) { close(); return }  // o desenho flutuante já foi fixado ou descartado por outra ação
        scope?.launch {
            busy = true
            val out = withContext(Dispatchers.Default) {
                val w = NativeMesh.nWarp(key, src, mw, mh)
                if (w == null) null else makeImage(w, mw, mh, k)
            }
            if (out != null && state.floating != null) state.floating = out
            state.commitFloating()
            close()
        }
    }

    /** O frame mudou com a malha aberta: a deformação fica fixa no frame onde começou e a sessão fecha. */
    fun frameChanged() {
        val state = st ?: return
        if (!active) return
        if (state.floating != null) {
            state.project = state.project.select(frameIndex)
            state.commitFloating()
        }
        close()
    }

    /** Desfaz a deformação e fecha a sessão (o desenho volta ao que era). */
    fun cancel() {
        val state = st ?: return
        if (!active) return
        if (state.floating != null) {
            original?.let { state.floating = it }
            state.commitFloating()
        }
        close()
    }

    private fun close() {
        NativeMesh.nClear(key)
        active = false
        busy = false
        hasMesh = false
        pts = FloatArray(0)
        tris = IntArray(0)
        trail.clear()
        cursor = null
        original = null
        src = IntArray(0)
        version++
    }

    // ---- ações do painel ----

    /** Generate Mesh: malha automática a partir do desenho, com o espaçamento atual. */
    fun generate(sw: Int = sheetW, sh: Int = sheetH) {
        val sc = scope ?: return
        if (!active && !busy) return
        val sp = safeSpacing(spacing, sw, sh)
        busy = true
        sc.launch {
            val n = withContext(Dispatchers.Default) { NativeMesh.generateMesh(key, src, mw, mh, sp * k) }
            hasMesh = n > 0
            refresh()
            busy = false
            if (autoPose) {
                // "Deformar este frame": malha automática + pose dos ossos + aplicar, num só passo.
                autoPose = false
                val ok = hasMesh && withContext(Dispatchers.Default) { NativeMesh.nSkin(key, frameIndex) }
                if (ok) {
                    refresh()
                    apply()
                } else {
                    toaster?.invoke(if (hasMesh) "Crie ossos no Rigging primeiro" else "Não foi possível gerar a malha")
                    cancel()
                }
                return@launch
            }
            requestRender()
        }
    }

    /** Skinning: a malha toma a pose que os ossos do layer têm no frame onde a sessão começou (ver Rigging). */
    fun poseFromBones(toast: (String) -> Unit) {
        val sc = scope ?: return
        if (!active || busy) return
        if (!hasMesh) { toast("Gere a malha primeiro"); return }
        busy = true
        sc.launch {
            val ok = withContext(Dispatchers.Default) { NativeMesh.nSkin(key, frameIndex) }
            if (!ok) toast("Crie ossos no Rigging primeiro")
            else {
                refresh()
                requestRender()
            }
            busy = false
        }
    }

    fun resetDeformation() {
        if (!hasMesh) return
        NativeMesh.nReset(key)
        refresh()
        requestRender()
    }

    // ---- toques (coordenadas da folha) ----

    fun pointerDown(p: Point) {
        if (!active) return
        when (tool) {
            MeshTool.SMUDGE -> cursor = p
            MeshTool.DRAW, MeshTool.CUT -> { trail.clear(); trail.add(p) }
        }
        version++
    }

    fun pointerMove(last: Point, p: Point) {
        if (!active) return
        when (tool) {
            MeshTool.SMUDGE -> {
                cursor = p
                if (hasMesh) {
                    val kf = k.toFloat()
                    NativeMesh.nSmudge(key, p.x * kf, p.y * kf, radius * kf, strength, (p.x - last.x) * kf, (p.y - last.y) * kf)
                    refreshPoints()
                    requestRender()
                }
            }
            MeshTool.DRAW -> {
                val l = trail.lastOrNull()
                if (l == null || hypot(p.x - l.x, p.y - l.y) > 2f) trail.add(p)
            }
            MeshTool.CUT -> {
                if (trail.size < 2) trail.add(p) else trail[1] = p
            }
        }
        version++
    }

    fun pointerUp(@Suppress("UNUSED_PARAMETER") p: Point) {
        if (!active) return
        when (tool) {
            MeshTool.SMUDGE -> cursor = null
            MeshTool.DRAW -> finishOutline()
            MeshTool.CUT -> {
                if (trail.size == 2 && hasMesh) {
                    val kf = k.toFloat()
                    val a = trail[0]
                    val b = trail[1]
                    NativeMesh.nCut(key, a.x * kf, a.y * kf, b.x * kf, b.y * kf)
                    refresh()
                    requestRender()
                }
                trail.clear()
            }
        }
        version++
    }

    fun pointerCancel() {
        trail.clear()
        cursor = null
        version++
    }

    private fun finishOutline() {
        val sc = scope ?: return
        if (trail.size < 3) { trail.clear(); return }
        val kf = k.toFloat()
        val xy = FloatArray(trail.size * 2)
        for (i in trail.indices) { xy[2 * i] = trail[i].x * kf; xy[2 * i + 1] = trail[i].y * kf }
        trail.clear()
        val sp = safeSpacing(spacing, sheetW, sheetH)
        busy = true
        sc.launch {
            val n = withContext(Dispatchers.Default) { NativeMesh.drawMesh(key, xy, sp * kf) }
            hasMesh = n > 0
            refresh()
            busy = false
            requestRender()
        }
    }

    // ---- imagem e geometria ----

    private fun refreshPoints() {
        pts = NativeMesh.nPoints(key)
        version++
    }

    private fun refresh() {
        pts = NativeMesh.nPoints(key)
        tris = NativeMesh.nTriangles(key)
        version++
    }

    /** Uma só deformação de cada vez, só a mais recente conta: os toques nunca esperam pela imagem. */
    private fun requestRender() {
        val sc = scope ?: return
        val state = st ?: return
        if (rendering) { again = true; return }
        rendering = true
        sc.launch {
            try {
                do {
                    again = false
                    val img = withContext(Dispatchers.Default) {
                        val out = NativeMesh.nWarp(key, src, mw, mh)
                        if (out == null) null else makeImage(out, mw, mh, k)
                    }
                    if (img != null && active && state.floating != null) state.floating = img
                } while (again && active)
            } finally {
                rendering = false
            }
        }
    }

    private fun makeImage(argb: IntArray, w: Int, h: Int, kk: Int): ImageData {
        val bmp = Bitmap.createBitmap(argb, w, h, Bitmap.Config.ARGB_8888)
        val source = ImageSource(transientPng(++counter), w, h)
        source.cache = bmp.asImageBitmap()
        val s = 1f / kk.toFloat()
        return ImageData(source, Affine(s, 0f, 0f, s, 0f, 0f))
    }

    private fun prepare(project: com.animationstudio.domain.Project, lid: Long, sw: Int, sh: Int): MeshPrep? {
        val kk = if (sw.toLong() * sh <= 1_200_000L) 2 else 1
        val px = renderLayerPixels(project, lid, sw, sh, kk) ?: return null
        var any = false
        for (v in px) if ((v ushr 24) != 0) { any = true; break }
        if (!any) return null
        val w = sw * kk
        val h = sh * kk
        val mask = ByteArray(w * h)
        mask.fill(255.toByte())
        val eraser = eraserForMask(mask, w, h, kk) ?: return null
        return MeshPrep(px, w, h, kk, eraser)
    }

    private fun safeSpacing(sp: Float, sw: Int, sh: Int): Float {
        // No máximo ~6000 pontos: acima disso a triangulação demora demasiado para uma ferramenta de toque.
        val minSp = sqrt(sw.toFloat() * sh.toFloat() / 6000f)
        return max(sp, max(minSp, 6f))
    }
}

/** Sobreposição da malha (arestas, pontos, contorno em curso, linha de corte e círculo do esfumar), em coordenadas da folha. */
internal fun DrawScope.drawMeshOverlay(m: MeshSession, scale: Float) {
    @Suppress("UNUSED_VARIABLE")
    val v = m.version
    val pts = m.pts
    val tris = m.tris
    val kf = m.k.toFloat()
    val line = Color(0xFF3DA5FF)
    val path = Path()
    var i = 0
    while (i + 2 < tris.size) {
        val a = tris[i] * 2
        val b = tris[i + 1] * 2
        val c = tris[i + 2] * 2
        if (a + 1 < pts.size && b + 1 < pts.size && c + 1 < pts.size) {
            path.moveTo(pts[a] / kf, pts[a + 1] / kf)
            path.lineTo(pts[b] / kf, pts[b + 1] / kf)
            path.lineTo(pts[c] / kf, pts[c + 1] / kf)
            path.close()
        }
        i += 3
    }
    drawPath(path, line.copy(alpha = 0.8f), style = Stroke(width = 1f / scale))
    var j = 0
    while (j + 1 < pts.size) {
        drawCircle(Color.White, 2.2f / scale, Offset(pts[j] / kf, pts[j + 1] / kf))
        j += 2
    }
    val trail = m.trail
    if (trail.size > 1) {
        val tp = Path()
        tp.moveTo(trail[0].x, trail[0].y)
        for (t in 1 until trail.size) tp.lineTo(trail[t].x, trail[t].y)
        if (m.tool == MeshTool.DRAW) tp.close()
        drawPath(tp, if (m.tool == MeshTool.CUT) Color(0xFFFF5470) else StudioColors.Accent, style = Stroke(width = 2f / scale))
    }
    val c = m.cursor
    if (c != null && m.tool == MeshTool.SMUDGE) {
        drawCircle(Color.White, m.radius, Offset(c.x, c.y), style = Stroke(width = 2f / scale))
        drawCircle(StudioColors.Accent, m.radius, Offset(c.x, c.y), style = Stroke(width = 1f / scale))
    }
}

/** Gesto com a malha aberta: 1 dedo usa a ferramenta da malha; 2 dedos movem e ampliam a folha. */
internal suspend fun AwaitPointerEventScope.meshGesture(down: PointerInputChange, m: MeshSession, st: EditorState) {
    down.consume()
    var last = st.view.screenToProject(Point(down.position.x, down.position.y))
    var nav = false
    m.pointerDown(last)
    do {
        val event = awaitPointerEvent()
        val pressed = event.changes.count { it.pressed }
        if (pressed >= 2) {
            if (!nav) { nav = true; m.pointerCancel() }
            val c = event.calculateCentroid(useCurrent = true)
            if (c.isSpecified) {
                val pan = event.calculatePan()
                val zoom = event.calculateZoom()
                st.view = st.view.panBy(pan.x, pan.y).zoomAround(Point(c.x, c.y), zoom)
            }
        } else if (pressed == 1 && !nav) {
            val ch = event.changes.firstOrNull { it.pressed }
            if (ch != null) {
                val p = st.view.screenToProject(Point(ch.position.x, ch.position.y))
                m.pointerMove(last, p)
                last = p
            }
        }
        event.changes.forEach { if (it.positionChanged()) it.consume() }
    } while (event.changes.any { it.pressed })
    if (!nav) m.pointerUp(last)
}

@Composable
private fun MeshButton(label: String, modifier: Modifier = Modifier, selected: Boolean = false, enabled: Boolean = true, onClick: () -> Unit) {
    val shape = RoundedCornerShape(9.dp)
    val tint = if (!enabled) StudioColors.InkDim.copy(alpha = 0.5f) else if (selected) Color.White else StudioColors.Ink
    Column(
        modifier.height(44.dp).clip(shape)
            .background(if (selected) StudioColors.Accent else StudioColors.Surface2)
            .border(1.dp, if (selected) StudioColors.Accent else StudioColors.Outline, shape)
            .clickable(enabled = enabled, onClick = onClick)
            .padding(horizontal = 3.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.Center,
    ) {
        Text(label, style = StudioType.Label.copy(fontSize = 10.sp, color = tint), textAlign = TextAlign.Center, maxLines = 2)
    }
}

@Composable
private fun MeshSlider(label: String, value: Float, range: ClosedFloatingPointRange<Float>, shown: String, onChange: (Float) -> Unit) {
    Column {
        Row(Modifier.width(StudioDims.PanelWidth + 40.dp), horizontalArrangement = Arrangement.SpaceBetween) {
            Text(label, style = StudioType.Caption)
            Text(shown, style = StudioType.Number)
        }
        Slider(
            value = value, onValueChange = onChange, valueRange = range,
            colors = SliderDefaults.colors(thumbColor = StudioColors.Accent, activeTrackColor = StudioColors.Accent, inactiveTrackColor = StudioColors.Surface3),
        )
    }
}

/** Painel da malha: ferramentas (Desenhar, Esfumar, Cortar), Gerar malha, espaçamento, tamanho, força, Repor, Cancelar e Aplicar. */
@Composable
internal fun MeshPanel(m: MeshSession, toast: (String) -> Unit) {
    val gap = StudioDims.Gap
    Column(
        Modifier.width(StudioDims.PanelWidth + 56.dp).studioCard(12.dp).padding(StudioDims.Pad),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.spacedBy(gap),
    ) {
        Text(if (m.busy) "MALHA…" else "MALHA", style = StudioType.Caption.copy(color = StudioColors.Accent))
        Row(horizontalArrangement = Arrangement.spacedBy(gap)) {
            MeshButton("Desenhar", Modifier.weight(1f), selected = m.tool == MeshTool.DRAW) { m.tool = MeshTool.DRAW }
            MeshButton("Esfumar", Modifier.weight(1f), selected = m.tool == MeshTool.SMUDGE) { m.tool = MeshTool.SMUDGE }
            MeshButton("Cortar", Modifier.weight(1f), selected = m.tool == MeshTool.CUT) { m.tool = MeshTool.CUT }
        }
        MeshButton("Gerar malha", Modifier.width(StudioDims.PanelWidth + 40.dp), enabled = !m.busy) { m.generate() }
        MeshButton("Pose dos ossos", Modifier.width(StudioDims.PanelWidth + 40.dp), enabled = m.hasMesh && !m.busy) { m.poseFromBones(toast) }
        MeshSlider("ESPAÇAMENTO", m.spacing, 10f..80f, "${m.spacing.toInt()}") { m.spacing = it }
        if (m.tool == MeshTool.SMUDGE) {
            MeshSlider("TAMANHO", m.radius, 15f..250f, "${m.radius.toInt()}") { m.radius = it }
            MeshSlider("FORÇA", m.strength, 0.05f..1f, "${(m.strength * 100f).toInt()}%") { m.strength = it }
        }
        Row(horizontalArrangement = Arrangement.spacedBy(gap)) {
            MeshButton("Repor", Modifier.weight(1f), enabled = m.hasMesh && !m.busy) { m.resetDeformation() }
            MeshButton("Cancelar", Modifier.weight(1f), enabled = !m.busy) { m.cancel() }
            MeshButton("Aplicar", Modifier.weight(1f), selected = true, enabled = !m.busy) { m.apply() }
        }
    }
}

// ---- Modo do layer (Traditional / Rigged / Hybrid) para o botão RIG ----

/** Estado do badge do layer ativo: modo mostrado, cor e se foi forçado à mão. A deteção corre num fio de fundo. */
@Stable
internal class RigUi {
    var mode by mutableStateOf(RigMode.TRADITIONAL)
    var manual by mutableStateOf(false)
    var color by mutableIntStateOf(0xFF4CAF50.toInt())
    val overrides = mutableStateMapOf<Long, Int>()
    /** Sobe a cada alteração de bones/keyframes para a deteção correr outra vez. */
    var rev by mutableIntStateOf(0)

    fun label(): String {
        val base = when (mode) {
            RigMode.TRADITIONAL -> "TRAD"
            RigMode.RIGGED -> "RIGGED"
            RigMode.HYBRID -> "HYBRID"
        }
        return if (manual) "$base*" else base
    }

    /** Auto -> Traditional -> Rigged -> Hybrid -> Auto. */
    fun cycle(layer: Long): String {
        val cur = overrides[layer] ?: -1
        val next = if (cur >= 2) -1 else cur + 1
        if (next < 0) overrides.remove(layer) else overrides[layer] = next
        return when (next) {
            0 -> "Layer forçado: Traditional"
            1 -> "Layer forçado: Rigged"
            2 -> "Layer forçado: Hybrid"
            else -> "Deteção automática"
        }
    }
}

@Composable
internal fun rememberRigUi(st: EditorState): RigUi {
    val ui = remember { RigUi() }
    val layerId = st.activeLayerId
    val frames = st.project.frameCount
    val forced = ui.overrides[layerId] ?: -1
    val rev = ui.rev
    LaunchedEffect(layerId, frames, forced, rev) {
        val d = withContext(Dispatchers.Default) {
            NativeRig.nSetFrames(layerId, frames)
            NativeRig.nSetOverride(layerId, forced)
            NativeRig.detect(layerId)
        }
        ui.mode = d.mode
        ui.manual = d.manual
        ui.color = NativeRig.badgeColor(d.mode)
    }
    return ui
}
