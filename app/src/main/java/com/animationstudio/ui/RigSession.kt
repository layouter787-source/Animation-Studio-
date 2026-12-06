package com.animationstudio.ui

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
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.AccountTree
import androidx.compose.material.icons.filled.GridOn
import androidx.compose.material3.Icon
import androidx.compose.material3.Slider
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
import com.animationstudio.domain.NativeSmartElements
import com.animationstudio.domain.Point
import com.animationstudio.domain.smartElementStrokes
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import kotlin.math.abs
import kotlin.math.hypot

enum class RigTool { ELEMENT, BONE, POSE, WEIGHT, IK }
internal enum class ElementSelectionMode { REPLACE, ADD, REMOVE }

/**
 * Sessão de rigging do layer ativo. Os ossos, as poses e os keyframes vivem no motor C++ (NativeRig); aqui só há o estado do
 * ecrã: ferramenta, osso selecionado e o osso que está a ser arrastado. Coordenadas em unidades da folha.
 * As poses, o IK e a deformação do desenho são calculados no motor nativo; aqui fica apenas o estado dos controlos.
 */
@Stable
internal class RigSession {
    var active by mutableStateOf(false)
    var tool by mutableStateOf(RigTool.BONE)
    var selected by mutableIntStateOf(-1)
    var selectedStrokeIds by mutableStateOf<Set<Long>>(emptySet())
    var elementSelectionMode by mutableStateOf(ElementSelectionMode.REPLACE)
    var selectionAmbiguous by mutableStateOf(false)
    var version by mutableIntStateOf(0)
    var layer = 0L
    var dragFrom by mutableStateOf<Point?>(null)
    var dragTo by mutableStateOf<Point?>(null)
    var weightRadius by mutableStateOf(42f)
    var weightValue by mutableStateOf(1f)
    var bendSign by mutableIntStateOf(1)
    private var manualBendSign = false
    var parentCandidate by mutableIntStateOf(-1)
    var branchMode by mutableStateOf(false)
    var parentCandidateAtTip by mutableStateOf(true)
    private var newBoneAtTip = true
    private var counter = 0
    private var dragBone = -1
    private var dragMode = 0  // 0 = rodar, 2 = mover a base (osso raiz)
    private var lastP: Point? = null
    private var parentOfNew = -1
    private var startedOnEmpty = false

    fun open(st: EditorState, rigUi: RigUi) {
        layer = st.activeLayerId
        NativeRig.nSetFrames(layer, st.project.frameCount)
        val hasExplicitTarget = NativeRig.nHasExplicitTarget(layer)
        selectedStrokeIds = NativeRig.nTargetStrokes(layer).toSet()
        elementSelectionMode = if (hasExplicitTarget) ElementSelectionMode.ADD else ElementSelectionMode.REPLACE
        selectionAmbiguous = false
        tool = if ((hasExplicitTarget && selectedStrokeIds.isEmpty()) || (!hasExplicitTarget && !NativeRig.nHasBones(layer))) RigTool.ELEMENT else RigTool.BONE
        selected = -1
        bendSign = 1
        manualBendSign = false
        dragFrom = null
        dragTo = null
        active = true
        bump(rigUi)
    }

    fun close() { active = false; dragFrom = null; dragTo = null; selected = -1 }

    private fun bump(rigUi: RigUi) { version++; rigUi.rev++ }

    private fun tol(st: EditorState): Float = 22f / st.view.scale.coerceAtLeast(0.05f)

    fun down(p: Point, st: EditorState) {
        if (tool == RigTool.ELEMENT) return
        val f = st.project.currentFrame
        val h = NativeRig.nHit(layer, f, p.x, p.y, tol(st))
        if (tool == RigTool.WEIGHT) {
            if (selected >= 0) NativeRig.nPaintWeight(layer, selected, p.x, p.y, weightRadius / st.view.scale.coerceAtLeast(0.05f), weightValue)
            lastP = p
        } else if (tool == RigTool.IK) {
            if (h[0] >= 0) selected = h[0]
            dragBone = selected
            if (dragBone >= 0 && !manualBendSign) preserveCurrentBendSide(dragBone, f)
            lastP = p
        } else if (tool == RigTool.POSE) {
            dragBone = h[0]
            dragMode = if (h[1] == 2) 2 else 0
            lastP = p
            if (h[0] >= 0) selected = h[0]
        } else {
            // Como no ToonSquid, o osso novo liga-se ao osso selecionado (ou ao que se tocou); sem seleção, é uma raiz.
            startedOnEmpty = h[0] < 0
            if (h[0] >= 0) {
                parentCandidate = h[0]
                parentCandidateAtTip = h[1] != 2 // tocar C0 escolhe a base; tocar uma ponta escolhe a articulação terminal
            }
            parentOfNew = if (branchMode && parentCandidate >= 0) parentCandidate else if (h[0] >= 0) h[0] else selected
            newBoneAtTip = if (branchMode) parentCandidateAtTip else true
            dragFrom = p
            dragTo = p
        }
    }

    /**
     * Mantém o lado da dobra já visível quando se inicia uma nova operação IK.
     * Só escolhe automaticamente quando o utilizador ainda não forçou um lado.
     */
    private fun preserveCurrentBendSide(endBone: Int, frame: Int) {
        val tree = NativeRig.nBoneTree(layer)
        var rootBone = -1
        var i = 0
        while (i + 2 < tree.size) {
            if (tree[i] == endBone) {
                rootBone = tree[i + 1]
                break
            }
            i += 3
        }
        if (rootBone < 0) return

        val pose = NativeRig.nPose(layer, frame)
        fun worldOf(id: Int): FloatArray? {
            var at = 0
            while (at + 4 < pose.size) {
                if (pose[at].toInt() == id) return pose.copyOfRange(at + 1, at + 5)
                at += 5
            }
            return null
        }
        val root = worldOf(rootBone) ?: return
        val end = worldOf(endBone) ?: return
        val targetX = end[2]
        val targetY = end[3]
        val cross = (targetX - root[0]) * (root[3] - root[1]) -
            (targetY - root[1]) * (root[2] - root[0])
        if (abs(cross) > 1f) bendSign = if (cross < 0f) 1 else -1
    }

    fun toggleBendDirection() {
        bendSign *= -1
        manualBendSign = true
    }

    fun updateBranchMode(enabled: Boolean) {
        branchMode = enabled
        if (enabled && parentCandidate < 0 && selected >= 0) {
            parentCandidate = selected
            parentCandidateAtTip = true
        }
    }

    fun toggleBranchAnchor() { parentCandidateAtTip = !parentCandidateAtTip }

    fun move(p: Point, st: EditorState, rigUi: RigUi) {
        if (tool == RigTool.WEIGHT) {
            if (selected >= 0 && lastP != p) {
                NativeRig.nPaintWeight(layer, selected, p.x, p.y, weightRadius / st.view.scale.coerceAtLeast(0.05f), weightValue)
                version++
            }
            lastP = p
        } else if (tool == RigTool.IK) {
            if (dragBone >= 0 && NativeRig.nSolveIK(layer, dragBone, st.project.currentFrame, p.x, p.y, bendSign)) version++
        } else if (tool == RigTool.POSE) {
            if (dragBone >= 0) {
                val f = st.project.currentFrame
                if (dragMode == 2) {
                    val lp = lastP
                    if (lp != null && NativeRig.nPoseShift(layer, dragBone, f, p.x - lp.x, p.y - lp.y)) version++
                    lastP = p
                } else if (NativeRig.nPoseDrag(layer, dragBone, f, p.x, p.y)) version++
            }
        } else if (dragFrom != null) dragTo = p
    }

    suspend fun up(p: Point, st: EditorState, rigUi: RigUi, toast: (String) -> Unit) {
        if (tool == RigTool.ELEMENT) {
            val projectSnapshot = st.project
            val hitRadius = tol(st)
            val result = withContext(Dispatchers.Default) {
                val candidates = projectSnapshot.smartElementStrokes(layer)
                NativeSmartElements.selectAt(candidates, p, hitRadius = hitRadius)
            }
            if (!result.found) {
                selectionAmbiguous = false
                toast("Não foi encontrado um traço próximo. Toque sobre a linha do personagem.")
            } else if (result.ambiguous || result.confidence < 0.5f) {
                selectionAmbiguous = true
                toast("Seleção ambígua. Toque numa parte mais afastada do outro personagem.")
            } else {
                val hitIds = result.strokeIds.toSet()
                val updatedIds = when (elementSelectionMode) {
                    ElementSelectionMode.REPLACE -> hitIds
                    ElementSelectionMode.ADD -> selectedStrokeIds + hitIds
                    ElementSelectionMode.REMOVE -> selectedStrokeIds - hitIds
                }
                if (elementSelectionMode == ElementSelectionMode.REMOVE && updatedIds == selectedStrokeIds) {
                    toast("Este grupo não faz parte do elemento atual")
                    return
                }
                if (!NativeRig.nSetTargetStrokes(layer, updatedIds.toLongArray())) {
                    toast("Não foi possível guardar a pertença dos traços")
                    return
                }
                selectedStrokeIds = updatedIds
                selectionAmbiguous = false
                selected = -1
                if (elementSelectionMode == ElementSelectionMode.REPLACE && selectedStrokeIds.isNotEmpty()) tool = RigTool.BONE
                bump(rigUi)
                toast(when (elementSelectionMode) {
                    ElementSelectionMode.REPLACE -> "Elemento isolado: ${selectedStrokeIds.size} traços"
                    ElementSelectionMode.ADD -> "Grupo acrescentado: ${selectedStrokeIds.size} traços no total"
                    ElementSelectionMode.REMOVE -> "Grupo removido: ${selectedStrokeIds.size} traços restantes"
                })
            }
            return
        }
        if (tool == RigTool.POSE || tool == RigTool.WEIGHT || tool == RigTool.IK) {
            if (dragBone >= 0 || tool == RigTool.WEIGHT) bump(rigUi)
            dragBone = -1
            lastP = null
        } else {
            val a = dragFrom
            if (a != null && hypot(p.x - a.x, p.y - a.y) < 8f / st.view.scale.coerceAtLeast(0.05f)) {
                // Toque (sem arrastar): no vazio tira a seleção; num osso seleciona-o.
                if (startedOnEmpty) { selected = -1; if (!branchMode) parentCandidate = -1 }
                else if (parentOfNew >= 0) { selected = parentOfNew; parentCandidate = parentOfNew }
                bump(rigUi)
            } else if (a != null) {
                val id = NativeRig.addBoneWorld(layer, parentOfNew, "osso ${++counter}", a.x, a.y, p.x, p.y, newBoneAtTip)
                if (id > 0) {
                    selected = id
                    if (!branchMode) { parentCandidate = id; parentCandidateAtTip = true }
                    bump(rigUi)
                } else toast("Arraste mais para criar o osso")
            }
            dragFrom = null
            dragTo = null
        }
    }

    fun cancelDrag() { dragFrom = null; dragTo = null; dragBone = -1; lastP = null }

    fun deleteSelected(rigUi: RigUi) {
        if (selected >= 0 && NativeRig.nRemoveBone(layer, selected)) { selected = -1; bump(rigUi) }
    }

    fun removeKey(st: EditorState, rigUi: RigUi) {
        if (selected >= 0 && NativeRig.nRemoveKey(layer, selected, st.project.currentFrame)) bump(rigUi)
    }

    /** Guarda a pose atual de todos os ossos como keyframe neste frame (o frame passa a contar como pose completa). */
    fun keyAll(st: EditorState, rigUi: RigUi) {
        val f = st.project.currentFrame
        val pose = NativeRig.nPose(layer, f)
        var i = 0
        while (i + 4 < pose.size) {
            NativeRig.nPoseDrag(layer, pose[i].toInt(), f, pose[i + 3], pose[i + 4])
            i += 5
        }
        bump(rigUi)
    }

    fun hasKeyHere(st: EditorState): Boolean {
        @Suppress("UNUSED_VARIABLE")
        val v = version
        return selected >= 0 && NativeRig.nHasKey(layer, selected, st.project.currentFrame)
    }
}

/** Realça o conjunto de traços pertencente ao elemento atualmente selecionado para este rig. */
internal fun DrawScope.drawRigElementTarget(r: RigSession, project: com.animationstudio.domain.Project, frameId: Long, scale: Float) {
    if (r.selectedStrokeIds.isEmpty()) return
    val layer = project.layers.firstOrNull { it.id == r.layer } ?: return
    val strokes = layer.drawingAt(frameId)?.strokes ?: return
    val lineColor = Color(0xFF00A8C8).copy(alpha = 0.9f)
    val lineWidth = 3.5f / scale.coerceAtLeast(0.05f)
    for (stroke in strokes) {
        if (stroke.persistentId !in r.selectedStrokeIds) continue
        val path = Path()
        when {
            stroke.image != null -> {
                val corners = stroke.image.corners()
                if (corners.isNotEmpty()) {
                    path.moveTo(corners.first().x, corners.first().y)
                    for (i in 1 until corners.size) path.lineTo(corners[i].x, corners[i].y)
                    path.close()
                }
            }
            stroke.fill != null -> {
                val f = stroke.fill
                val x0 = f.x * f.unit
                val y0 = f.y * f.unit
                val x1 = (f.x + f.w) * f.unit
                val y1 = (f.y + f.h) * f.unit
                path.moveTo(x0, y0); path.lineTo(x1, y0); path.lineTo(x1, y1); path.lineTo(x0, y1); path.close()
            }
            stroke.points.size > 1 -> {
                path.moveTo(stroke.points.first().x, stroke.points.first().y)
                for (p in stroke.points.drop(1)) path.lineTo(p.x, p.y)
            }
            stroke.points.size == 1 -> {
                val p = stroke.points[0]
                drawCircle(lineColor, maxOf(lineWidth, stroke.width), Offset(p.x, p.y))
            }
        }
        if (!path.isEmpty) drawPath(path, lineColor, style = Stroke(width = maxOf(lineWidth, stroke.width * 1.5f)))
    }
}

/** Ossos: cada osso é uma linha com a articulação à esquerda e a ponta (alça) à direita; o selecionado a azul. */
internal fun DrawScope.drawRigOverlay(r: RigSession, scale: Float, frame: Int) {
    @Suppress("UNUSED_VARIABLE")
    val v = r.version

    // Onion skin do esqueleto: poses dos frames vizinhos aparecem discretamente atrás da pose atual.
    fun drawGhost(at: Int, tint: Color) {
        if (at < 0) return
        val ghost = NativeRig.nPose(r.layer, at)
        var g = 0
        while (g + 4 < ghost.size) {
            val a = Offset(ghost[g + 1], ghost[g + 2])
            val b = Offset(ghost[g + 3], ghost[g + 4])
            drawLine(tint, a, b, strokeWidth = 2f / scale)
            drawCircle(tint, 3f / scale, b)
            g += 5
        }
    }
    drawGhost(frame - 1, Color(0xFFFF6B6B).copy(alpha = 0.28f))
    drawGhost(frame + 1, Color(0xFF54C7A2).copy(alpha = 0.28f))

    val parents = HashMap<Int, Int>()
    val tree = NativeRig.nBoneTree(r.layer)
    var ti = 0
    while (ti + 2 < tree.size) {
        parents[tree[ti]] = tree[ti + 1]
        ti += 3
    }
    val pose = NativeRig.nPose(r.layer, frame)
    var i = 0
    while (i + 4 < pose.size) {
        val id = pose[i].toInt()
        val a = Offset(pose[i + 1], pose[i + 2])
        val b = Offset(pose[i + 3], pose[i + 4])
        val sel = id == r.selected
        val col = if (sel) Color(0xFF3DA5FF) else Color(0xFFFFB74D)
        drawLine(Color.Black.copy(alpha = 0.58f), a, b, strokeWidth = 6f / scale)
        drawLine(col, a, b, strokeWidth = 3.5f / scale)

        // C0 é o pivô da raiz. Cada articulação seguinte é desenhada uma só vez
        // na ponta do osso pai, evitando anéis duplicados sobre o mesmo nó.
        if (parents[id] == -1) {
            drawCircle(Color.Black.copy(alpha = 0.65f), 9f / scale, a)
            drawCircle(Color.White, 6.5f / scale, a, style = Stroke(1.7f / scale))
            drawCircle(col, 2.2f / scale, a)
        }
        drawCircle(Color.Black.copy(alpha = 0.65f), 8f / scale, b)
        drawCircle(col, 6.2f / scale, b)
        drawCircle(Color.White, 6.2f / scale, b, style = Stroke(1.5f / scale))
        i += 5
    }
    val f = r.dragFrom
    val t = r.dragTo
    if (f != null && t != null) drawLine(StudioColors.Accent, Offset(f.x, f.y), Offset(t.x, t.y), strokeWidth = 3f / scale)
}

/** Um dedo usa a ferramenta; dois dedos deslocam e ampliam a folha. */
internal suspend fun AwaitPointerEventScope.rigGesture(down: PointerInputChange, r: RigSession, st: EditorState, rigUi: RigUi, scope: CoroutineScope, toast: (String) -> Unit) {
    down.consume()
    var last = st.view.screenToProject(Point(down.position.x, down.position.y))
    var nav = false
    r.down(last, st)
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
    if (!nav) scope.launch { r.up(last, st, rigUi, toast) }
}

@Composable
private fun RigBtn(label: String, modifier: Modifier = Modifier, selected: Boolean = false, enabled: Boolean = true, onClick: () -> Unit) {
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

/** Painel do rigging: Osso/Pose, apagar osso, tirar keyframe, modo do layer (automático ou forçado) e Fechar. */
@Composable
internal fun RigPanel(r: RigSession, rigUi: RigUi, st: EditorState, toast: (String) -> Unit) {
    val gap = StudioDims.Gap
    val wide = Modifier.width(StudioDims.PanelWidth + 40.dp)
    Column(
        Modifier.width(StudioDims.PanelWidth + 56.dp).studioCard(12.dp).padding(StudioDims.Pad),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.spacedBy(gap),
    ) {
        Text("RIGGING", style = StudioType.Caption.copy(color = StudioColors.Accent))
        Text("C0 = pivô/raiz da cadeia • os nós seguintes são articulações", style = StudioType.Caption)
        Row(horizontalArrangement = Arrangement.spacedBy(gap)) {
            RigBtn(
                "Elemento", Modifier.weight(1f), selected = r.tool == RigTool.ELEMENT,
                enabled = true,
            ) { r.tool = RigTool.ELEMENT }
            RigBtn("Osso", Modifier.weight(1f), selected = r.tool == RigTool.BONE, enabled = r.selectedStrokeIds.isNotEmpty() || NativeRig.nHasBones(r.layer)) { r.tool = RigTool.BONE }
        }
        if (r.tool == RigTool.ELEMENT) {
            Row(horizontalArrangement = Arrangement.spacedBy(gap)) {
                RigBtn("Nova", Modifier.weight(1f), selected = r.elementSelectionMode == ElementSelectionMode.REPLACE) { r.elementSelectionMode = ElementSelectionMode.REPLACE }
                RigBtn("Somar", Modifier.weight(1f), selected = r.elementSelectionMode == ElementSelectionMode.ADD) { r.elementSelectionMode = ElementSelectionMode.ADD }
                RigBtn("Retirar", Modifier.weight(1f), selected = r.elementSelectionMode == ElementSelectionMode.REMOVE) { r.elementSelectionMode = ElementSelectionMode.REMOVE }
            }
        }
        Row(horizontalArrangement = Arrangement.spacedBy(gap)) {
            RigBtn("Pose", Modifier.weight(1f), selected = r.tool == RigTool.POSE) { r.tool = RigTool.POSE }
            RigBtn("Pesos", Modifier.weight(1f), selected = r.tool == RigTool.WEIGHT, enabled = r.selected >= 0) { r.tool = RigTool.WEIGHT }
            RigBtn("IK", Modifier.weight(1f), selected = r.tool == RigTool.IK, enabled = r.selected >= 0) { r.tool = RigTool.IK }
        }
        Text(
            when {
                r.selectedStrokeIds.isNotEmpty() -> "Elemento associado: ${r.selectedStrokeIds.size} traços"
                r.selectionAmbiguous -> "Seleção ambígua: tente tocar numa zona exclusiva"
                NativeRig.nHasExplicitTarget(r.layer) -> "Nenhum traço associado: este rig não deforma o desenho"
                !NativeRig.nHasBones(r.layer) -> "Selecione um elemento antes de criar os ossos"
                else -> "Rig antigo sem alvo: mantém compatibilidade com a camada inteira"
            },
            style = StudioType.Caption, modifier = wide,
        )
        if (r.tool == RigTool.WEIGHT) {
            Text("Influência do osso selecionado", style = StudioType.Caption)
            Text("Raio: ${r.weightRadius.toInt()} px", style = StudioType.Caption)
            Slider(value = r.weightRadius, onValueChange = { r.weightRadius = it }, valueRange = 8f..180f)
            Text(if (r.weightValue >= 0f) "Aumentar influência: ${(r.weightValue * 100).toInt()}%" else "Apagar influência: ${(-r.weightValue * 100).toInt()}%", style = StudioType.Caption)
            Slider(value = r.weightValue, onValueChange = { r.weightValue = it }, valueRange = -1f..1f)
            RigBtn("Limpar pesos deste osso", wide) { NativeRig.nClearWeights(r.layer, r.selected); r.version++; rigUi.rev++ }
        }
        if (r.tool == RigTool.IK) {
            Text("Arraste a ponta do osso terminal. O rig conserva o lado da dobra atual.", style = StudioType.Caption)
            RigBtn(if (r.bendSign > 0) "Dobra: lado A" else "Dobra: lado B", wide) { r.toggleBendDirection() }
        }
        Row(horizontalArrangement = Arrangement.spacedBy(gap)) {
            RigBtn("Limites ±90°", Modifier.weight(1f), enabled = r.selected >= 0) {
                NativeRig.nSetLimits(r.layer, r.selected, -1.5707963f, 1.5707963f); r.version++; rigUi.rev++
            }
            RigBtn("Influência 80", Modifier.weight(1f), enabled = r.selected >= 0) {
                NativeRig.nSetInfluenceRadius(r.layer, r.selected, 80f); r.version++; rigUi.rev++
            }
        }
        Text("ESTRUTURA DO ESQUELETO", style = StudioType.Caption.copy(color = StudioColors.Accent))
        RigBtn(if (r.branchMode) "Modo filial: ATIVO" else "Modo filial: desligado", wide, selected = r.branchMode) {
            r.updateBranchMode(!r.branchMode)
        }
        RigBtn("Ponto de ligação: ${if (r.parentCandidateAtTip) "ponta" else "base C0"}", wide, enabled = r.parentCandidate >= 0) {
            r.toggleBranchAnchor(); r.version++
        }
        Text(if (r.parentCandidate >= 0) "Ligação escolhida: #${r.parentCandidate}" else "Escolhe uma articulação ou C0 na folha ou na hierarquia.", style = StudioType.Caption)
        Text("HIERARQUIA", style = StudioType.Caption.copy(color = StudioColors.Accent))
        val hierarchy = NativeRig.nBoneTree(r.layer)
        if (hierarchy.isEmpty()) Text("Ainda não há ossos", style = StudioType.Caption)
        else {
            val siblingCounts = HashMap<String, Int>()
            var countIndex = 0
            while (countIndex + 2 < hierarchy.size) {
                val parentId = hierarchy[countIndex + 1]
                val atTip = hierarchy[countIndex + 2] != 0
                val key = "$parentId:$atTip"
                siblingCounts[key] = (siblingCounts[key] ?: 0) + 1
                countIndex += 3
            }
            var index = 0
            while (index + 2 < hierarchy.size) {
                val id = hierarchy[index]
                val parent = hierarchy[index + 1]
                val atTip = hierarchy[index + 2] != 0
                val siblingKey = "$parent:$atTip"
                val kind = if (parent < 0) "C0 · RAIZ" else if ((siblingCounts[siblingKey] ?: 0) > 1) "C2 · FILIAL" else "C1 · ARTICULAÇÃO"
                Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                    RigBtn("$kind  #$id", Modifier.weight(1f), selected = r.parentCandidate == id) { r.parentCandidate = id; r.parentCandidateAtTip = true; r.selected = id; r.version++ }
                    RigBtn("↑", enabled = true) { NativeRig.nMoveBone(r.layer, id, -1); r.version++; rigUi.rev++ }
                    RigBtn("↓", enabled = true) { NativeRig.nMoveBone(r.layer, id, 1); r.version++; rigUi.rev++ }
                }
                index += 3
            }
        }
        Row(horizontalArrangement = Arrangement.spacedBy(gap)) {
            RigBtn("Selecionar #${r.parentCandidate}", Modifier.weight(1f), enabled = r.parentCandidate >= 0) {
                r.selected = r.parentCandidate; r.version++
            }
            RigBtn("Tornar raiz", Modifier.weight(1f), enabled = r.selected >= 0) {
                if (NativeRig.nSetParent(r.layer, r.selected, -1, true)) { r.version++; rigUi.rev++ }
            }
        }
        RigBtn("Definir #${r.parentCandidate} como pai", wide, enabled = r.selected >= 0 && r.parentCandidate >= 0 && r.selected != r.parentCandidate) {
            if (NativeRig.nSetParent(r.layer, r.selected, r.parentCandidate, r.parentCandidateAtTip)) { r.version++; rigUi.rev++ }
            else toast("Hierarquia inválida: não é permitido criar ciclos")
        }
        Text(
            if (r.tool == RigTool.ELEMENT) when (r.elementSelectionMode) {
                ElementSelectionMode.REPLACE -> "Toque num traço para substituir a seleção pelo grupo ligado."
                ElementSelectionMode.ADD -> "Toque em traços separados para acrescentar partes ao mesmo personagem."
                ElementSelectionMode.REMOVE -> "Toque num grupo incorreto para o retirar do personagem."
            }
            else if (r.tool == RigTool.BONE) {
                if (r.branchMode) "Modo filial: cria vários ossos no mesmo nó. Escolhe C0 para ramificar na base ou uma articulação para ramificar na ponta."
                else if (r.selected >= 0) "Arraste para criar um osso ligado ao osso selecionado. Ativa Modo filial para criar braços/pernas independentes no mesmo nó."
                else "Arraste no desenho para criar o osso raiz do esqueleto. Depois continua a cadeia selecionando o osso anterior."
            } else if (r.tool == RigTool.POSE) "Arraste a ponta ou o corpo para rodar o osso. Arraste C0 para mover a cadeia inteira; as articulações mantêm-se ligadas."
            else if (r.tool == RigTool.WEIGHT) "Pinte sobre o desenho para aumentar a influência do osso selecionado. Os pesos são usados pelo motor nativo."
            else "Arraste a ponta do osso terminal para resolver a cadeia IK de dois segmentos.",
            style = StudioType.Caption, modifier = wide,
        )
        Row(horizontalArrangement = Arrangement.spacedBy(gap)) {
            RigBtn("Apagar osso", Modifier.weight(1f), enabled = r.selected >= 0) { r.deleteSelected(rigUi) }
            RigBtn("Tirar key", Modifier.weight(1f), enabled = r.hasKeyHere(st)) { r.removeKey(st, rigUi) }
        }
        RigBtn("Key em todos os ossos", wide) { r.keyAll(st, rigUi); toast("Pose guardada neste frame") }
        RigBtn("Modo: ${rigUi.label()}", wide) { toast(rigUi.cycle(st.activeLayerId)) }
        RigBtn("Fechar", wide, selected = true) { r.close() }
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
                RigBtn("Malha", Modifier.fillWidthDp()) { open = false; onMesh() }
                Column(Modifier.fillWidthDp()) {
                    RigBtn("Rigging", Modifier.fillWidthDp()) { open = false; onRig() }
                    Text(rigLabel, style = StudioType.Caption.copy(color = rigColor), modifier = Modifier.padding(top = 2.dp))
                }
            }
        }
    }
}

private fun Modifier.fillWidthDp(): Modifier = this.then(Modifier.width(134.dp))
