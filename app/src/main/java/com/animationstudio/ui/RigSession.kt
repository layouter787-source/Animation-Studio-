package com.animationstudio.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.calculateCentroid
import androidx.compose.foundation.gestures.calculatePan
import androidx.compose.foundation.gestures.calculateZoom
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.AccountTree
import androidx.compose.material.icons.filled.GridOn
import androidx.compose.material3.Icon
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.Stable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.isSpecified
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.input.pointer.AwaitPointerEventScope
import androidx.compose.ui.input.pointer.PointerInputChange
import androidx.compose.ui.input.pointer.positionChanged
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.animationstudio.domain.NativeRig
import com.animationstudio.domain.Point
import kotlin.math.hypot

/** Ferramentas do rigging: criar ossos, transformar (FK), pintar pesos e IK. */
enum class RigTool { BONE, POSE, WEIGHT, IK }

/**
 * Sessão de rigging do layer ativo. Ossos, poses, pesos, IK e keyframes vivem no motor C++ (NativeRig); o desenho é deformado
 * ao vivo por RigArt. Aqui só há o estado do ecrã: ferramenta, osso selecionado, o arrasto em curso e as opções das ferramentas.
 * Coordenadas em unidades da folha.
 *
 * Modelo (como no ToonSquid): o frame de BIND é a pose de repouso. Ossos e pesos criam-se nele; a animação (poses e keyframes) faz-se
 * nos outros frames, e o desenho do bind acompanha os ossos sem ser copiado nem apagado.
 */
@Stable
internal class RigSession {
    var active by mutableStateOf(false)
    var tool by mutableStateOf(RigTool.BONE)
    var selected by mutableIntStateOf(-1)
    /** Muda a cada alteração: a sobreposição e o painel lêem-no para se refazerem. */
    var version by mutableIntStateOf(0)
    var layer = 0L
    var dragFrom by mutableStateOf<Point?>(null)
    var dragTo by mutableStateOf<Point?>(null)
    /** Posição do dedo com o pincel de pesos (pré-visualização do raio). */
    var cursor by mutableStateOf<Point?>(null)

    /** Raio do pincel de pesos em píxeis do ecrã e força 0..1; [weightErase] tira influência em vez de dar. */
    var weightRadius by mutableStateOf(42f)
    var weightValue by mutableStateOf(0.8f)
    var weightErase by mutableStateOf(false)
    /** Nº de ossos da cadeia IK (2..6), contados a partir do osso terminal para os pais, e lado da dobra (se a cadeia está esticada). */
    var ikChain by mutableIntStateOf(2)
    var bendSign by mutableIntStateOf(1)
    /** Transformar: arrastar a ponta também estica o osso (stretch). */
    var stretch by mutableStateOf(false)
    /** Novos ossos nascem na ponta do pai (articulação) ou na base dele (ramo paralelo). */
    var attachTip by mutableStateOf(true)
    /** O próximo toque num osso define-o como pai do osso selecionado. */
    var pickingParent by mutableStateOf(false)

    private var dragBone = -1
    private var dragMode = 0  // 0 = rodar, 2 = mover a base (osso raiz)
    private var lastP: Point? = null
    private var parentOfNew = -1
    private var startedOnEmpty = false
    private var painted = false

    fun open(st: EditorState, rigUi: RigUi) {
        layer = st.activeLayerId
        NativeRig.nSetFrames(layer, st.project.frameCount)
        st.project.layers.firstOrNull { it.id == layer }?.let { RigArt.ensureBind(st.project, it) }
        selected = -1
        dragFrom = null
        dragTo = null
        pickingParent = false
        active = true
        bump(rigUi)
    }

    fun close() {
        active = false
        dragFrom = null
        dragTo = null
        cursor = null
        selected = -1
        pickingParent = false
    }

    /** Alteração terminada: refaz a deteção, a gravação e o desenho. */
    fun bump(rigUi: RigUi) {
        version++
        rigUi.rev++
        RigArt.touch()
    }

    /** Alteração durante um arrasto: só refaz o desenho. */
    private fun live() {
        version++
        RigArt.touch()
    }

    private fun tol(st: EditorState): Float = 22f / st.view.scale.coerceAtLeast(0.05f)

    private fun frame(st: EditorState): Int = RigArt.poseIndex(layer, st.project)

    /** Frame de repouso (bind): só aí se criam ossos e pesos. Sem bind ainda, o frame atual passa a sê-lo ao criar o primeiro osso. */
    fun atBind(st: EditorState): Boolean = RigArt.bindOf(layer) == null || frame(st) < 0

    fun goToBind(st: EditorState) {
        val i = RigArt.bindIndex(layer, st.project)
        if (i >= 0) st.selectFrame(i)
    }

    fun selectTool(t: RigTool, st: EditorState, toast: (String) -> Unit) {
        tool = t
        pickingParent = false
        if ((t == RigTool.BONE || t == RigTool.WEIGHT) && !atBind(st)) {
            goToBind(st)
            toast("Frame de repouso (bind): aqui criam-se ossos e pesos")
        }
    }

    fun down(p: Point, st: EditorState, toast: (String) -> Unit) {
        val f = frame(st)
        val animate = tool == RigTool.POSE || tool == RigTool.IK
        if (animate && f < 0) {
            toast("Este é o frame de repouso (bind). Vá a outro frame para animar")
            dragBone = -1
            return
        }
        if ((tool == RigTool.BONE || tool == RigTool.WEIGHT) && !atBind(st)) {
            goToBind(st)
            toast("Frame de repouso (bind): aqui criam-se ossos e pesos")
            dragBone = -1
            return
        }
        val h = NativeRig.nHit(layer, f, p.x, p.y, tol(st))
        if (pickingParent) {
            pickingParent = false
            if (selected >= 0 && h[0] >= 0 && h[0] != selected) {
                if (NativeRig.nSetParent(layer, selected, h[0], attachTip)) live() else toast("Hierarquia inválida: não pode criar ciclos")
            }
            dragBone = -1
            return
        }
        when (tool) {
            RigTool.WEIGHT -> {
                painted = false
                cursor = p
                paintAt(p, st)
                lastP = p
            }
            RigTool.IK -> {
                if (h[0] >= 0) selected = h[0]
                dragBone = selected
                lastP = p
            }
            RigTool.POSE -> {
                dragBone = h[0]
                dragMode = if (h[1] == 2) 2 else 0
                lastP = p
                if (h[0] >= 0) selected = h[0]
            }
            RigTool.BONE -> {
                // Como no ToonSquid, o osso novo liga-se ao osso selecionado (ou ao que se tocou); sem seleção, é uma raiz.
                startedOnEmpty = h[0] < 0
                parentOfNew = if (h[0] >= 0) h[0] else selected
                dragFrom = p
                dragTo = p
            }
        }
    }

    private fun paintAt(p: Point, st: EditorState) {
        if (selected < 0) return
        val r = weightRadius / st.view.scale.coerceAtLeast(0.05f)
        val v = if (weightErase) -weightValue else weightValue
        if (NativeRig.nPaintWeight(layer, selected, p.x, p.y, r, v)) { painted = true; live() }
    }

    fun move(p: Point, st: EditorState, rigUi: RigUi) {
        val f = frame(st)
        when (tool) {
            RigTool.WEIGHT -> {
                cursor = p
                val lp = lastP
                if (lp != null && hypot(p.x - lp.x, p.y - lp.y) > 3f / st.view.scale.coerceAtLeast(0.05f)) {
                    paintAt(p, st)
                    lastP = p
                }
            }
            RigTool.IK -> if (dragBone >= 0 && f >= 0 && NativeRig.nSolveChainIK(layer, dragBone, ikChain, f, p.x, p.y, bendSign)) live()
            RigTool.POSE -> if (dragBone >= 0 && f >= 0) {
                if (dragMode == 2) {
                    val lp = lastP
                    if (lp != null && NativeRig.nPoseShift(layer, dragBone, f, p.x - lp.x, p.y - lp.y)) live()
                    lastP = p
                } else if ((if (stretch) NativeRig.nPoseStretch(layer, dragBone, f, p.x, p.y) else NativeRig.nPoseDrag(layer, dragBone, f, p.x, p.y))) live()
            }
            RigTool.BONE -> if (dragFrom != null) dragTo = p
        }
    }

    fun up(p: Point, st: EditorState, rigUi: RigUi, toast: (String) -> Unit) {
        when (tool) {
            RigTool.POSE, RigTool.IK -> {
                if (dragBone >= 0) bump(rigUi)
                dragBone = -1
                lastP = null
            }
            RigTool.WEIGHT -> {
                if (painted) bump(rigUi)
                painted = false
                lastP = null
                cursor = null
            }
            RigTool.BONE -> endBone(p, st, rigUi, toast)
        }
    }

    private fun endBone(p: Point, st: EditorState, rigUi: RigUi, toast: (String) -> Unit) {
        val a = dragFrom
        dragFrom = null
        dragTo = null
        if (a == null) return
        if (hypot(p.x - a.x, p.y - a.y) < 8f / st.view.scale.coerceAtLeast(0.05f)) {
            // Toque (sem arrastar): no vazio tira a seleção; num osso seleciona-o.
            if (startedOnEmpty) selected = -1 else if (parentOfNew >= 0) selected = parentOfNew
            bump(rigUi)
            return
        }
        if (RigArt.bindOf(layer) == null) {
            val art = st.project.layers.firstOrNull { it.id == layer }?.drawingAt(st.project.currentFrameId)?.strokes
            if (art.isNullOrEmpty()) { toast("Desenhe o personagem antes de criar ossos"); return }
            RigArt.setBind(layer, st.project.currentFrameId)
        }
        val n = NativeRig.bones(layer).size + 1
        val id = NativeRig.addBoneWorld(layer, parentOfNew, "osso $n", a.x, a.y, p.x, p.y, attachTip)
        if (id > 0) { selected = id; bump(rigUi) } else toast("Arraste mais para criar o osso")
    }

    fun cancelDrag() {
        dragFrom = null
        dragTo = null
        dragBone = -1
        lastP = null
        cursor = null
    }

    fun deleteSelected(rigUi: RigUi) {
        if (selected >= 0 && NativeRig.nRemoveBone(layer, selected)) {
            selected = -1
            if (!NativeRig.nHasBones(layer)) RigArt.clear(layer)
            bump(rigUi)
        }
    }

    fun removeKey(st: EditorState, rigUi: RigUi) {
        val f = frame(st)
        if (selected >= 0 && f >= 0 && NativeRig.nRemoveKey(layer, selected, f)) bump(rigUi)
    }

    /** Guarda a pose atual de todos os ossos como keyframes neste frame. */
    fun keyAll(st: EditorState, rigUi: RigUi): Boolean {
        val f = frame(st)
        if (f < 0) return false
        val n = NativeRig.nKeyAll(layer, f)
        if (n > 0) bump(rigUi)
        return n > 0
    }

    /** Apaga a pose deste frame (todos os keyframes de ossos nele). */
    fun resetPose(st: EditorState, rigUi: RigUi): Boolean {
        val f = frame(st)
        if (f < 0) return false
        val n = NativeRig.nResetPose(layer, f)
        if (n > 0) bump(rigUi)
        return n > 0
    }

    /** Copia a pose do frame anterior para o atual. */
    fun copyPrevious(st: EditorState, rigUi: RigUi): Boolean {
        val f = frame(st)
        if (f < 1) return false
        val n = NativeRig.nCopyPose(layer, f - 1, f)
        if (n > 0) bump(rigUi)
        return n > 0
    }

    fun hasKeyHere(st: EditorState): Boolean {
        @Suppress("UNUSED_VARIABLE")
        val v = version
        val f = frame(st)
        return selected >= 0 && f >= 0 && NativeRig.nHasKey(layer, selected, f)
    }
}

private val BoneOrange = Color(0xFFFFB74D)
private val BoneBlue = Color(0xFF3DA5FF)
private val BoneGreen = Color(0xFF54C7A2)

/** Um osso como no Harmony: losango alongado, largo perto da base e a afinar até à ponta. */
private fun boneShape(a: Offset, b: Offset, scale: Float): Path {
    val dx = b.x - a.x
    val dy = b.y - a.y
    val len = hypot(dx, dy).coerceAtLeast(1e-3f)
    val ux = dx / len
    val uy = dy / len
    val w = minOf(9f / scale, len * 0.22f)
    val mx = a.x + ux * len * 0.18f
    val my = a.y + uy * len * 0.18f
    val path = Path()
    path.moveTo(a.x, a.y)
    path.lineTo(mx - uy * w, my + ux * w)
    path.lineTo(b.x, b.y)
    path.lineTo(mx + uy * w, my - ux * w)
    path.close()
    return path
}

/** Ossos, cadeia IK, pré-visualização do pincel de pesos e marcas de peso do osso selecionado. [frame] vem de [RigArt.poseIndex]. */
internal fun DrawScope.drawRigOverlay(r: RigSession, scale: Float, frame: Int, frameCount: Int, bindIndex: Int) {
    @Suppress("UNUSED_VARIABLE")
    val v = r.version
    val props = NativeRig.bones(r.layer)
    val parentOf = HashMap<Int, Int>()
    for (b in props) parentOf[b.id] = b.parent

    // Ossos dos frames vizinhos (fantasma): vermelho = antes, verde = depois.
    fun ghost(index: Int, color: Color) {
        if (index < 0 || index >= frameCount || r.tool == RigTool.BONE || r.tool == RigTool.WEIGHT) return
        val g = NativeRig.nPose(r.layer, if (index == bindIndex) -1 else index)
        var k = 0
        while (k + 4 < g.size) {
            drawLine(color, Offset(g[k + 1], g[k + 2]), Offset(g[k + 3], g[k + 4]), strokeWidth = 2f / scale)
            k += 5
        }
    }
    if (frame >= 0) {
        ghost(frame - 1, Color(0xFFFF6B6B).copy(alpha = 0.35f))
        ghost(frame + 1, BoneGreen.copy(alpha = 0.35f))
    }

    // Cadeia IK: o osso selecionado e os (ikChain - 1) pais, ligados pela ponta.
    val chain = HashSet<Int>()
    if (r.tool == RigTool.IK && r.selected >= 0) {
        var id = r.selected
        var n = 0
        while (id >= 0 && n < r.ikChain) {
            chain.add(id)
            id = parentOf[id] ?: -1
            n++
        }
    }

    val pose = NativeRig.nPose(r.layer, frame)
    var i = 0
    while (i + 4 < pose.size) {
        val id = pose[i].toInt()
        val a = Offset(pose[i + 1], pose[i + 2])
        val b = Offset(pose[i + 3], pose[i + 4])
        val sel = id == r.selected
        val col = if (sel) BoneBlue else if (id in chain) BoneGreen else BoneOrange
        val shape = boneShape(a, b, scale)
        drawPath(shape, col.copy(alpha = if (sel) 0.8f else 0.55f))
        drawPath(shape, Color.Black.copy(alpha = 0.7f), style = Stroke(1.4f / scale))
        if ((parentOf[id] ?: -1) < 0) {
            // Pivô da raiz.
            drawCircle(Color.Black.copy(alpha = 0.7f), 8f / scale, a)
            drawCircle(Color.White, 6f / scale, a, style = Stroke(1.6f / scale))
            drawCircle(col, 2.4f / scale, a)
        }
        drawCircle(Color.Black.copy(alpha = 0.7f), 7.5f / scale, b)
        drawCircle(col, 5.8f / scale, b)
        drawCircle(Color.White, 5.8f / scale, b, style = Stroke(1.4f / scale))
        i += 5
    }

    if (r.tool == RigTool.WEIGHT && r.selected >= 0) {
        val s = NativeRig.nWeightStamps(r.layer, r.selected)
        val first = maxOf(0, s.size / 4 - 500)
        var k = first * 4
        while (k + 3 < s.size) {
            val c = if (s[k + 3] >= 0f) BoneBlue else Color(0xFFFF6B6B)
            drawCircle(c.copy(alpha = 0.10f + 0.12f * kotlin.math.abs(s[k + 3])), s[k + 2], Offset(s[k], s[k + 1]))
            k += 4
        }
        val cur = r.cursor
        if (cur != null) {
            val rad = r.weightRadius / scale
            drawCircle(Color.White.copy(alpha = 0.9f), rad, Offset(cur.x, cur.y), style = Stroke(1.5f / scale))
        }
    }
    val f = r.dragFrom
    val t = r.dragTo
    if (f != null && t != null) drawLine(StudioColors.Accent, Offset(f.x, f.y), Offset(t.x, t.y), strokeWidth = 3f / scale)
}

/** Um dedo usa a ferramenta; dois dedos deslocam e ampliam a folha. */
internal suspend fun AwaitPointerEventScope.rigGesture(down: PointerInputChange, r: RigSession, st: EditorState, rigUi: RigUi, toast: (String) -> Unit) {
    down.consume()
    var last = st.view.screenToProject(Point(down.position.x, down.position.y))
    var nav = false
    r.down(last, st, toast)
    do {
        val event = awaitPointerEvent()
        val pressed = event.changes.count { it.pressed }
        if (pressed >= 2) {
            if (!nav) { nav = true; r.cancelDrag() }
            val c = event.calculateCentroid(useCurrent = true)
            if (c.isSpecified) {
                val pan = event.calculatePan()
                val zoom = event.calculateZoom()
                st.view = st.view.panBy(pan.x, pan.y).zoomAround(Point(c.x, c.y), zoom)
            }
        } else if (pressed == 1 && !nav) {
            val ch = event.changes.firstOrNull { it.pressed }
            if (ch != null) {
                last = st.view.screenToProject(Point(ch.position.x, ch.position.y))
                r.move(last, st, rigUi)
            }
        }
        event.changes.forEach { if (it.positionChanged()) it.consume() }
    } while (event.changes.any { it.pressed })
    if (!nav) r.up(last, st, rigUi, toast)
}

@Composable
internal fun RigBtn(label: String, modifier: Modifier = Modifier, selected: Boolean = false, enabled: Boolean = true, onClick: () -> Unit) {
    val shape = RoundedCornerShape(9.dp)
    val tint = if (!enabled) StudioColors.InkDim.copy(alpha = 0.5f) else if (selected) Color.White else StudioColors.Ink
    Column(
        modifier.height(40.dp).clip(shape)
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

/**
 * O botão único das ferramentas de malha e de rigging: fica num canto livre (não atrapalha o desenho). Toque abre duas opções,
 * "Malha" e "Rigging"; com uma delas ativa, tocar no botão sai dela.
 */
@Composable
internal fun MeshRigButton(
    meshActive: Boolean,
    rigActive: Boolean,
    rigLabel: String,
    rigColor: Color,
    onMesh: () -> Unit,
    onRig: () -> Unit,
    onExit: () -> Unit,
    modifier: Modifier = Modifier,
    menuAlignEnd: Boolean = true,
) {
    var open by remember { mutableStateOf(false) }
    val active = meshActive || rigActive
    Column(modifier, horizontalAlignment = if (menuAlignEnd) Alignment.End else Alignment.Start) {
        FloatingCell(selected = active || open, onClick = { if (active) { open = false; onExit() } else open = !open }) { tint ->
            Icon(if (rigActive) Icons.Default.AccountTree else Icons.Default.GridOn, "Malha e rigging", tint = tint, modifier = Modifier.size(StudioDims.Icon))
        }
        if (open && !active) {
            Column(
                Modifier.padding(top = 6.dp).width(150.dp).studioCard(12.dp).padding(StudioDims.Pad),
                verticalArrangement = Arrangement.spacedBy(StudioDims.Gap),
            ) {
                RigBtn("Malha", Modifier.width(134.dp)) { open = false; onMesh() }
                Column(Modifier.width(134.dp)) {
                    RigBtn("Rigging", Modifier.width(134.dp)) { open = false; onRig() }
                    Text(rigLabel, style = StudioType.Caption.copy(color = rigColor), modifier = Modifier.padding(top = 2.dp))
                }
            }
        }
    }
}
