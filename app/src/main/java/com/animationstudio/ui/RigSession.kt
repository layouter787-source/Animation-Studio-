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
import androidx.compose.runtime.LaunchedEffect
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
    var weightValue by mutableStateOf(0.65f)
    var removeWeight by mutableStateOf(false)
    var weightCursor by mutableStateOf<Point?>(null)
    var influenceRadius by mutableStateOf(0f)
    var bendSign by mutableIntStateOf(1)
    // 0 = cadeia completa até à raiz; valores positivos limitam a quantidade de ossos.
    var ikChainLength by mutableIntStateOf(0)
    var ikIterations by mutableIntStateOf(96)
    var ikInfluence by mutableStateOf(1f)
    private var manualBendSign = false
    var parentCandidate by mutableIntStateOf(-1)
    var branchMode by mutableStateOf(false)
    var newBoneBendy by mutableStateOf(false)
    var handleEditMode by mutableStateOf(false)
    var settingPoleTarget by mutableStateOf(false)
    var parentCandidateAtTip by mutableStateOf(true)
    private var newBoneAtTip = true
    private var counter = 0
    private var dragBone = -1
    private var dragHandleSide = 0
    private var placingPoleTarget = false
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
        tool = RigTool.BONE
        selected = -1
        bendSign = 1
        ikChainLength = 0
        ikIterations = 96
        ikInfluence = 1f
        manualBendSign = false
        handleEditMode = false
        settingPoleTarget = false
        placingPoleTarget = false
        dragHandleSide = 0
        dragFrom = null
        dragTo = null
        weightCursor = null
        active = true
        bump(rigUi)
    }

    fun close() {
        active = false
        dragFrom = null; dragTo = null; selected = -1
        dragBone = -1; dragHandleSide = 0; placingPoleTarget = false; lastP = null
        handleEditMode = false; settingPoleTarget = false; weightCursor = null
    }

    private fun bump(rigUi: RigUi) { version++; rigUi.rev++ }

    /** Troca de ferramenta sem deixar estados transitórios da ferramenta anterior ativos. */
    fun selectTool(next: RigTool, rigUi: RigUi) {
        if (tool == next) return
        tool = next
        dragFrom = null; dragTo = null
        dragBone = -1; dragHandleSide = 0; placingPoleTarget = false; lastP = null
        weightCursor = null
        handleEditMode = false
        settingPoleTarget = false
        manualBendSign = false
        bump(rigUi)
    }

    private fun tol(st: EditorState): Float = 22f / st.view.scale.coerceAtLeast(0.05f)

    fun down(p: Point, st: EditorState) {
        if (tool == RigTool.ELEMENT) return
        val f = st.project.currentFrame
        if (tool == RigTool.BONE && handleEditMode) {
            val side = if (selected >= 0 && NativeRig.nIsBendy(layer, selected))
                NativeRig.nHitBendyHandle(layer, selected, f, p.x, p.y, tol(st))
            else 0
            if (side != 0) {
                dragBone = selected; dragHandleSide = side; lastP = p
                return
            }
            // Toque fora das alças (ou seleção já não curva): sai do modo de alças
            // e deixa o mesmo toque continuar para a seleção normal de ossos.
            handleEditMode = false
        }
        if(tool==RigTool.IK && settingPoleTarget && selected>=0){
            placingPoleTarget=true;lastP=p;return
        }
        val h = NativeRig.nHit(layer, f, p.x, p.y, tol(st))
        if (tool == RigTool.WEIGHT) {
            weightCursor = p
            if (selected >= 0) {
                val amount = if (removeWeight) -weightValue else weightValue
                NativeRig.nPaintWeight(layer, selected, p.x, p.y, weightRadius / st.view.scale.coerceAtLeast(0.05f), amount)
            }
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

    /** Quantos ossos existem na cadeia ancestral efetiva do osso selecionado. */
    fun ikAvailableChainLength(): Int {
        if (selected < 0) return 1
        val tree = NativeRig.nBoneTree(layer)
        var id = selected
        var count = 0
        while (id >= 0 && count < 256) {
            var parent = -1
            var parentAtTip = false
            var found = false
            var i = 0
            while (i + 2 < tree.size) {
                if (tree[i] == id) {
                    parent = tree[i + 1]
                    parentAtTip = tree[i + 2] != 0
                    found = true
                    break
                }
                i += 3
            }
            if (!found) break
            count++
            if (parent < 0 || !parentAtTip) break
            id = parent
        }
        return count.coerceAtLeast(1)
    }

    fun cycleIKChainLength() {
        val total = ikAvailableChainLength()
        ikChainLength = when {
            total <= 1 -> 0
            ikChainLength == 0 -> 1
            ikChainLength >= total -> 0
            else -> ikChainLength + 1
        }
    }

    fun cycleIKIterations() {
        ikIterations = when (ikIterations) {
            48 -> 96
            96 -> 160
            160 -> 240
            else -> 48
        }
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
            weightCursor = p
            if (selected >= 0 && lastP != p) {
                val amount = if (removeWeight) -weightValue else weightValue
                NativeRig.nPaintWeight(layer, selected, p.x, p.y, weightRadius / st.view.scale.coerceAtLeast(0.05f), amount)
                version++
            }
            lastP = p
        } else if (tool == RigTool.BONE && dragHandleSide != 0) {
            if(dragBone>=0 && NativeRig.nSetBendyHandleFromPoint(layer,dragBone,dragHandleSide,st.project.currentFrame,p.x,p.y)){
                version++;rigUi.rev++
            }
        } else if (tool == RigTool.IK) {
            if (!placingPoleTarget && dragBone >= 0 &&
                NativeRig.nSolveIKAdvanced(
                    layer, dragBone, st.project.currentFrame, p.x, p.y, bendSign,
                    ikChainLength, ikIterations, ikInfluence
                )) {
                // A pose do osso e a deformação do desenho são renderizadas em canvases distintos.
                // Invalidar só a overlay atualizava os ossos, mas deixava o desenho com a pose anterior.
                version++
                rigUi.rev++
            }
        } else if (tool == RigTool.POSE) {
            if (dragBone >= 0) {
                val f = st.project.currentFrame
                if (dragMode == 2) {
                    val lp = lastP
                    if (lp != null && NativeRig.nPoseShift(layer, dragBone, f, p.x - lp.x, p.y - lp.y)) {
                        version++
                        rigUi.rev++
                    }
                    lastP = p
                } else if (NativeRig.nPoseDrag(layer, dragBone, f, p.x, p.y)) {
                    version++
                    rigUi.rev++
                }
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
        if(tool==RigTool.IK && placingPoleTarget){
            placingPoleTarget=false;lastP=null
            val endBone=selected
            if(endBone>=0 && NativeRig.nSetPoleTarget(layer,endBone,p.x,p.y)){
                settingPoleTarget=false;bump(rigUi);toast("Alvo de dobra definido")
            }else toast("Não foi possível definir o alvo de dobra")
            return
        }
        if(tool==RigTool.BONE && dragHandleSide!=0){
            dragHandleSide=0;dragBone=-1;lastP=null;bump(rigUi);return
        }
        if (tool == RigTool.POSE || tool == RigTool.WEIGHT || tool == RigTool.IK) {
            if (dragBone >= 0 || tool == RigTool.WEIGHT) bump(rigUi)
            dragBone = -1
            lastP = null
            if (tool == RigTool.WEIGHT) weightCursor = null
        } else {
            val a = dragFrom
            // Primeiro contacto com o desenho: o alvo do rig é inferido automaticamente.
            // Um simples toque fixa o personagem; um arrasto também cria logo o primeiro osso.
            val needsAutomaticTarget = startedOnEmpty && selectedStrokeIds.isEmpty() && !NativeRig.nHasBones(layer)
            if (a != null && needsAutomaticTarget) {
                val snapshot = st.project
                val hitRadius = tol(st)
                val result = withContext(Dispatchers.Default) {
                    NativeSmartElements.selectAt(
                        snapshot.smartElementStrokes(layer), a,
                        hitRadius = hitRadius, touchGap = 1.5f, ambiguityDelta = 4f
                    )
                }
                if (!result.found) {
                    dragFrom = null; dragTo = null
                    selectionAmbiguous = false
                    toast("Não encontrei o desenho nesse ponto. Começa o arrasto sobre uma linha do personagem.")
                    return
                }
                if (result.ambiguous || result.confidence < 0.42f) {
                    dragFrom = null; dragTo = null
                    selectionAmbiguous = true
                    toast("Há partes muito próximas. Toca numa zona mais central do personagem para o reconhecer.")
                    return
                }
                val ids = result.strokeIds.toSet()
                if (ids.isEmpty() || !NativeRig.nSetTargetStrokes(layer, ids.toLongArray())) {
                    dragFrom = null; dragTo = null
                    toast("Não foi possível associar automaticamente o desenho ao rig.")
                    return
                }
                selectedStrokeIds = ids
                selectionAmbiguous = false
                bump(rigUi)
                if (hypot(p.x - a.x, p.y - a.y) < 8f / st.view.scale.coerceAtLeast(0.05f)) {
                    dragFrom = null; dragTo = null
                    toast("Personagem reconhecido. Agora arrasta sobre ele para criar o primeiro osso.")
                    return
                }
            }
            if (a != null && hypot(p.x - a.x, p.y - a.y) < 8f / st.view.scale.coerceAtLeast(0.05f)) {
                // Toque (sem arrastar): no vazio tira a seleção; num osso seleciona-o.
                if (startedOnEmpty) { selected = -1; handleEditMode=false; if (!branchMode) parentCandidate = -1 }
                else if (parentOfNew >= 0) {
                    if(selected!=parentOfNew)handleEditMode=false
                    selected = parentOfNew; parentCandidate = parentOfNew
                }
                bump(rigUi)
            } else if (a != null) {
                val id = NativeRig.addBoneWorld(layer, parentOfNew, "osso ${++counter}", a.x, a.y, p.x, p.y, newBoneAtTip)
                if (id > 0) {
                    if (newBoneBendy) NativeRig.nSetBendy(layer,id,true,8)
                    selected = id
                    handleEditMode = false
                    if (!branchMode) { parentCandidate = id; parentCandidateAtTip = true }
                    bump(rigUi)
                } else toast("Arraste mais para criar o osso")
            }
            dragFrom = null
            dragTo = null
        }
    }

    fun cancelDrag() { dragFrom = null; dragTo = null; dragBone = -1; dragHandleSide = 0; placingPoleTarget = false; lastP = null; weightCursor = null }

    fun deleteSelected(rigUi: RigUi) {
        if (selected >= 0 && NativeRig.nRemoveBone(layer, selected)) {
            selected = -1
            handleEditMode = false
            settingPoleTarget = false
            placingPoleTarget = false
            dragBone = -1; dragHandleSide = 0; lastP = null
            parentCandidate = -1
            bump(rigUi)
        }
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

/** Ossos: cada osso é uma linha com a articulação à esquerda e a ponta (alça) à direita. */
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
    val curveData=NativeRig.nBoneCurves(r.layer,frame)
    val bendyHandleData=if(r.handleEditMode && r.selected>=0)NativeRig.nBendyHandles(r.layer,frame) else FloatArray(0)
    val curves=HashMap<Int,List<Offset>>()
    var ci=0
    while(ci+1<curveData.size){
        val id=curveData[ci++].toInt();val count=curveData[ci++].toInt()
        if(count<2||count>25||ci+count*2>curveData.size)break
        val pts=ArrayList<Offset>(count)
        repeat(count){pts.add(Offset(curveData[ci],curveData[ci+1]));ci+=2}
        curves[id]=pts
    }
    var i = 0
    while (i + 4 < pose.size) {
        val id = pose[i].toInt()
        val a = Offset(pose[i + 1], pose[i + 2])
        val b = Offset(pose[i + 3], pose[i + 4])
        val sel = id == r.selected
        val col = if (sel) Color(0xFFFFD180) else Color(0xFFFFB74D)
        val curve=curves[id]
        if(curve!=null&&curve.size>1){
            val path=Path().apply{moveTo(curve.first().x,curve.first().y);for(pt in curve.drop(1))lineTo(pt.x,pt.y)}
            drawPath(path,Color.Black.copy(alpha=0.58f),style=Stroke(width=6f/scale))
            drawPath(path,col,style=Stroke(width=3.5f/scale))
        }else{
            drawLine(Color.Black.copy(alpha = 0.58f), a, b, strokeWidth = 6f / scale)
            drawLine(col, a, b, strokeWidth = 3.5f / scale)
        }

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
    if(r.handleEditMode && r.selected>=0){
        var hi=0
        while(hi+8<bendyHandleData.size){
            if(bendyHandleData[hi].toInt()==r.selected){
                val p0=Offset(bendyHandleData[hi+1],bendyHandleData[hi+2])
                val h1=Offset(bendyHandleData[hi+3],bendyHandleData[hi+4])
                val p3=Offset(bendyHandleData[hi+5],bendyHandleData[hi+6])
                val h2=Offset(bendyHandleData[hi+7],bendyHandleData[hi+8])
                drawLine(Color.White.copy(alpha=0.85f),p0,h1,strokeWidth=2f/scale)
                drawLine(Color.White.copy(alpha=0.85f),p3,h2,strokeWidth=2f/scale)
                drawCircle(Color.Black.copy(alpha=0.7f),8f/scale,h1);drawCircle(StudioColors.Accent,5.5f/scale,h1)
                drawCircle(Color.Black.copy(alpha=0.7f),8f/scale,h2);drawCircle(StudioColors.Accent,5.5f/scale,h2)
                break
            }
            hi+=9
        }
    }
    if (r.tool == RigTool.WEIGHT && r.selected >= 0) {
        val cursor = r.weightCursor
        if (cursor != null) {
            val center = Offset(cursor.x, cursor.y)
            val radius = r.weightRadius / scale.coerceAtLeast(0.05f)
            val color = if (r.removeWeight) Color(0xFFFF667A) else StudioColors.Accent
            drawCircle(color.copy(alpha = 0.10f), radius, center)
            drawCircle(color, radius, center, style = Stroke(width = 1.4f / scale))
        }
    }
    if(r.tool==RigTool.IK && r.selected>=0){
        val pole=NativeRig.nPoleTarget(r.layer,r.selected)
        if(pole.size>=2){
            val c=Offset(pole[0],pole[1]);val arm=9f/scale
            drawLine(Color(0xFFB388FF),Offset(c.x-arm,c.y),Offset(c.x+arm,c.y),strokeWidth=2.2f/scale)
            drawLine(Color(0xFFB388FF),Offset(c.x,c.y-arm),Offset(c.x,c.y+arm),strokeWidth=2.2f/scale)
            drawCircle(Color(0xFFB388FF),3.5f/scale,c)
        }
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

/** Painel simples de rigging: seleção do elemento, ossos, pose e IK. */
@Composable
internal fun RigPanel(r: RigSession, rigUi: RigUi, st: EditorState, toast: (String) -> Unit) {
    val gap = StudioDims.Gap
    val wide = Modifier.width(StudioDims.PanelWidth + 40.dp)
    var tutorialOpen by remember { mutableStateOf(false) }
    var tutorialTrack by remember { mutableIntStateOf(0) }
    var tutorialStep by remember { mutableIntStateOf(0) }
    val rigLessons = listOf(
        "Preparar o desenho" to "Mantém o personagem numa camada de desenho. Traços separados e linhas legíveis ajudam o reconhecimento automático, sobretudo quando há personagens próximos.",
        "Reconhecimento automático" to "Com a ferramenta Ossos ativa, toca ou começa a arrastar diretamente sobre uma linha do personagem. O Animation Studio identifica o grupo de traços; já não precisas de abrir Elemento nem de o marcar a azul.",
        "Criar a primeira cadeia" to "Arrasta do ponto de origem até à primeira articulação. Depois continua a partir da ponta do osso anterior para ligar braço, antebraço, mão, perna e pé.",
        "Curvas e ossos flexíveis" to "Seleciona um osso e ativa Osso curvo. Usa as alças apenas quando precisares de ajustar manualmente a curvatura; o modo automático mantém a curva natural.",
        "Posar o personagem" to "Abre Pose e arrasta as pontas ou as bases dos ossos. O desenho acompanha a estrutura através dos pesos de deformação.",
        "Animar com IK" to "Abre IK e arrasta a ponta da cadeia. A solução usa os ancestrais ligados, preserva os comprimentos e permite ajustar o comprimento da cadeia e a influência.",
        "Guardar a pose" to "Usa Guardar pose para criar os keyframes dos ossos no frame atual. Repete noutras posições da timeline para construir o movimento."
    )
    val animationLessons = listOf(
        "Organizar a cena" to "Separa personagens, cenários e elementos que precisem de movimentos independentes em camadas próprias. Dá nomes claros às camadas.",
        "Criar frames" to "Na timeline, cria um frame vazio para desenhar uma nova pose ou duplica o frame atual para preservar o desenho e alterar apenas o movimento.",
        "Usar onion skin" to "Ativa a pele de cebola para ver os frames anteriores e seguintes. Usa-a como referência para manter volume, proporção e continuidade.",
        "Criar movimento" to "Desenha poses-chave primeiro. Depois acrescenta frames intermédios para controlar aceleração, desaceleração, arcos e espaçamento.",
        "Rever a animação" to "Reproduz em loop e verifica silhueta, contacto com o chão, antecipação e continuidade. Corrige os frames que provocam saltos.",
        "Enquadrar com a câmara" to "Ativa o modo Câmara para ajustar posição, zoom e rotação do enquadramento. Cria keyframes de câmara para movimentos de plano.",
        "Exportar" to "Usa Exportar sequência para imagens ou Exportar vídeo para gerar uma pré-visualização final. Confirma FPS e resolução antes de exportar."
    )
    val lessons = if (tutorialTrack == 0) rigLessons else animationLessons
    tutorialStep = tutorialStep.coerceIn(0, lessons.lastIndex)

    Column(
        Modifier.width(StudioDims.PanelWidth + 40.dp).studioCard(12.dp).padding(StudioDims.Pad),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.spacedBy(gap),
    ) {
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(gap)) {
            Text("Rigging", style = StudioType.Caption.copy(color = StudioColors.Accent), modifier = Modifier.weight(1f))
            RigBtn("Fechar") { r.close() }
        }
        Row(horizontalArrangement = Arrangement.spacedBy(gap)) {
            RigBtn("Ossos", Modifier.weight(1f), selected = r.tool == RigTool.BONE) { r.selectTool(RigTool.BONE, rigUi) }
            RigBtn("Pose", Modifier.weight(1f), selected = r.tool == RigTool.POSE,
                enabled = NativeRig.nHasBones(r.layer)) { r.selectTool(RigTool.POSE, rigUi) }
        }
        Row(horizontalArrangement = Arrangement.spacedBy(gap)) {
            RigBtn("IK", Modifier.weight(1f), selected = r.tool == RigTool.IK,
                enabled = NativeRig.nHasBones(r.layer)) { r.selectTool(RigTool.IK, rigUi) }
            RigBtn(if (tutorialOpen) "Fechar guia" else "Aprender", Modifier.weight(1f), selected = tutorialOpen) {
                tutorialOpen = !tutorialOpen
            }
        }

        Row(horizontalArrangement = Arrangement.spacedBy(gap)) {
            RigBtn("Elemento", Modifier.weight(1f), selected = r.tool == RigTool.ELEMENT) { r.selectTool(RigTool.ELEMENT, rigUi) }
            RigBtn("Pesos", Modifier.weight(1f), selected = r.tool == RigTool.WEIGHT, enabled = r.selected >= 0) { r.selectTool(RigTool.WEIGHT, rigUi) }
        }

        if (r.tool == RigTool.ELEMENT) {
            Text("ALVO DO PERSONAGEM", style = StudioType.Caption.copy(color = StudioColors.InkDim), modifier = wide)
            Row(horizontalArrangement = Arrangement.spacedBy(gap)) {
                RigBtn("Substituir", Modifier.weight(1f), selected = r.elementSelectionMode == ElementSelectionMode.REPLACE) { r.elementSelectionMode = ElementSelectionMode.REPLACE }
                RigBtn("Adicionar", Modifier.weight(1f), selected = r.elementSelectionMode == ElementSelectionMode.ADD) { r.elementSelectionMode = ElementSelectionMode.ADD }
                RigBtn("Remover", Modifier.weight(1f), selected = r.elementSelectionMode == ElementSelectionMode.REMOVE) { r.elementSelectionMode = ElementSelectionMode.REMOVE }
            }
            Text("Toque ou arraste sobre as linhas do personagem; a seleção é aplicada ao levantar o dedo.", style = StudioType.Caption, modifier = wide)
        }

        val boneTree = NativeRig.nBoneTree(r.layer)
        if (boneTree.isNotEmpty()) {
            Text("HIERARQUIA", style = StudioType.Caption.copy(color = StudioColors.InkDim), modifier = wide)
            val parentById = HashMap<Int, Int>()
            var treeIndex = 0
            while (treeIndex + 2 < boneTree.size) {
                parentById[boneTree[treeIndex]] = boneTree[treeIndex + 1]
                treeIndex += 3
            }
            fun boneDepth(boneId: Int): Int {
                var parentId = parentById[boneId] ?: -1
                var depth = 0
                var guard = 0
                while (parentId >= 0 && guard++ < boneTree.size / 3) {
                    depth++
                    parentId = parentById[parentId] ?: -1
                }
                return depth.coerceAtMost(5)
            }
            var item = 0
            while (item + 2 < boneTree.size) {
                val boneId = boneTree[item]
                val parentId = boneTree[item + 1]
                val attachedAtTip = boneTree[item + 2] != 0
                val indent = boneDepth(boneId) * 8
                Row(verticalAlignment = Alignment.CenterVertically) {
                    RigBtn(
                        (if (parentId < 0) "● " else if (attachedAtTip) "↳ " else "⌞ ") + "Osso " + boneId,
                        Modifier.weight(1f).padding(start = indent.dp),
                        selected = r.selected == boneId,
                    ) {
                        r.selected = boneId
                        r.parentCandidate = boneId
                        r.influenceRadius = NativeRig.nInfluenceRadius(r.layer, boneId)
                        r.version++
                    }
                }
                item += 3
            }
            Row(horizontalArrangement = Arrangement.spacedBy(gap)) {
                RigBtn("Subir", Modifier.weight(1f), enabled = r.selected >= 0) { if (NativeRig.nMoveBone(r.layer, r.selected, -1)) { r.version++; rigUi.rev++ } }
                RigBtn("Descer", Modifier.weight(1f), enabled = r.selected >= 0) { if (NativeRig.nMoveBone(r.layer, r.selected, 1)) { r.version++; rigUi.rev++ } }
                RigBtn("Apagar", Modifier.weight(1f), enabled = r.selected >= 0) { r.deleteSelected(rigUi) }
            }
        }

        if (r.tool == RigTool.WEIGHT && r.selected >= 0) {
            LaunchedEffect(r.layer, r.selected) { r.influenceRadius = NativeRig.nInfluenceRadius(r.layer, r.selected) }
            Text("PINTURA DE PESOS", style = StudioType.Caption.copy(color = StudioColors.InkDim), modifier = wide)
            Row(horizontalArrangement = Arrangement.spacedBy(gap)) {
                RigBtn("Adicionar", Modifier.weight(1f), selected = !r.removeWeight) { r.removeWeight = false }
                RigBtn("Reduzir", Modifier.weight(1f), selected = r.removeWeight) { r.removeWeight = true }
                RigBtn("Limpar", Modifier.weight(1f)) { NativeRig.nClearWeights(r.layer, r.selected); r.version++; rigUi.rev++ }
            }
            Text("Tamanho do pincel: " + r.weightRadius.toInt() + " px", style = StudioType.Caption, modifier = wide)
            Slider(value = r.weightRadius, onValueChange = { r.weightRadius = it }, valueRange = 8f..180f)
            Text("Força: " + (r.weightValue * 100f).toInt() + "%", style = StudioType.Caption, modifier = wide)
            Slider(value = r.weightValue, onValueChange = { r.weightValue = it }, valueRange = 0.05f..1f)
            val radiusLabel = if (r.influenceRadius <= 0f) "Automático" else r.influenceRadius.toInt().toString() + " px"
            Text("Raio de influência: " + radiusLabel, style = StudioType.Caption, modifier = wide)
            Slider(value = r.influenceRadius, onValueChange = { value ->
                r.influenceRadius = value
                NativeRig.nSetInfluenceRadius(r.layer, r.selected, value)
                r.version++
                rigUi.rev++
            }, valueRange = 0f..220f)
        }

        if (r.tool == RigTool.POSE) {
            Text("POSE E KEYFRAMES", style = StudioType.Caption.copy(color = StudioColors.InkDim), modifier = wide)
            Row(horizontalArrangement = Arrangement.spacedBy(gap)) {
                RigBtn("Guardar pose completa", Modifier.weight(1f)) { r.keyAll(st, rigUi); toast("Pose guardada no frame " + (st.project.currentFrame + 1)) }
                RigBtn("Remover chave", Modifier.weight(1f), enabled = r.hasKeyHere(st)) { r.removeKey(st, rigUi) }
            }
        }

        if (r.tool == RigTool.BONE) {
            Row(horizontalArrangement = Arrangement.spacedBy(gap)) {
                RigBtn(if (r.branchMode) "Ramo ativo" else "Ramo livre", Modifier.weight(1f), selected = r.branchMode) { r.updateBranchMode(!r.branchMode); r.version++ }
                RigBtn(if (r.parentCandidateAtTip) "Ligar à ponta" else "Ligar à base", Modifier.weight(1f), selected = !r.parentCandidateAtTip) { r.toggleBranchAnchor(); r.version++ }
            }
            val curved=if(r.selected>=0)NativeRig.nIsBendy(r.layer,r.selected) else r.newBoneBendy
            RigBtn(if(r.selected>=0){if(curved)"Osso curvo" else "Osso reto"}else{if(curved)"Novo: curvo" else "Novo: reto"},wide){
                if(r.selected>=0){NativeRig.nSetBendy(r.layer,r.selected,!curved,8);r.handleEditMode=false;r.version++;rigUi.rev++}
                else r.newBoneBendy=!r.newBoneBendy
            }
            if(r.selected>=0 && curved) Row(horizontalArrangement=Arrangement.spacedBy(gap)){
                RigBtn(if(r.handleEditMode)"Fechar alças" else "Editar alças",Modifier.weight(1f),selected=r.handleEditMode){
                    r.handleEditMode=!r.handleEditMode
                }
                RigBtn("Auto",Modifier.weight(1f),enabled=NativeRig.nHasManualBendyHandles(r.layer,r.selected)){
                    NativeRig.nResetBendyHandles(r.layer,r.selected,0);r.handleEditMode=false;r.version++;rigUi.rev++
                }
            }
        }
        if(r.tool==RigTool.IK && r.selected>=0) {
            Row(horizontalArrangement=Arrangement.spacedBy(gap)){
                RigBtn(if(r.settingPoleTarget)"Toque na folha…" else "Definir polo",Modifier.weight(1f),selected=r.settingPoleTarget){
                    r.settingPoleTarget=!r.settingPoleTarget
                }
                RigBtn("Limpar",Modifier.weight(1f),enabled=NativeRig.nHasPoleTarget(r.layer,r.selected)){
                    NativeRig.nClearPoleTarget(r.layer,r.selected);r.settingPoleTarget=false;r.version++;rigUi.rev++
                }
            }
            Row(horizontalArrangement=Arrangement.spacedBy(gap)){
                val chainLabel = if(r.ikChainLength==0) "Cadeia: completa" else "Cadeia: ${r.ikChainLength}/${r.ikAvailableChainLength()}"
                RigBtn(chainLabel,Modifier.weight(1f)){ r.cycleIKChainLength() }
                RigBtn("Iterações: ${r.ikIterations}",Modifier.weight(1f)){ r.cycleIKIterations() }
            }
            Row(verticalAlignment=Alignment.CenterVertically, horizontalArrangement=Arrangement.spacedBy(gap)){
                Text("Influência ${(r.ikInfluence*100f).toInt()}%", style=StudioType.Caption, modifier=Modifier.width(82.dp))
                Slider(
                    value=r.ikInfluence,
                    onValueChange={ r.ikInfluence=it },
                    valueRange=0f..1f,
                    modifier=Modifier.weight(1f),
                )
            }
        }

        Text(
            when {
                r.selectionAmbiguous -> "Seleção incerta · toque numa zona mais isolada"
                r.selectedStrokeIds.isNotEmpty() -> "Personagem reconhecido automaticamente · ${r.selectedStrokeIds.size} traços"
                NativeRig.nHasExplicitTarget(r.layer) -> "Nenhum traço selecionado"
                !NativeRig.nHasBones(r.layer) -> "Selecione o personagem"
                else -> "Rig existente · camada inteira"
            },
            style = StudioType.Caption,
            modifier = wide,
        )

        val instruction = when (r.tool) {
            RigTool.ELEMENT -> "A seleção manual foi substituída pelo reconhecimento automático."
            RigTool.BONE -> when {
                r.handleEditMode -> "Arraste as alças circulares para ajustar a curvatura."
                r.selected >= 0 -> "Arraste para criar outro osso ligado."
                r.selectedStrokeIds.isEmpty() -> "Arraste diretamente sobre o desenho: o personagem será reconhecido automaticamente e o primeiro osso será criado."
                else -> "Arraste sobre o personagem para criar outro osso ligado." 
            }
            RigTool.POSE -> "Arraste a ponta ou a base do osso para ajustar a pose."
            RigTool.IK -> if(r.settingPoleTarget) "Toque na folha para indicar o lado da dobra." else "Arraste a ponta do último osso. A cadeia pode incluir todos os ancestrais ou um comprimento definido."
            RigTool.WEIGHT -> "Ferramenta de pesos."
        }
        Text(instruction, style = StudioType.Caption, modifier = wide)

        Row(horizontalArrangement = Arrangement.spacedBy(gap)) {
            RigBtn("Apagar osso", Modifier.weight(1f), enabled = r.selected >= 0) { r.deleteSelected(rigUi) }
            RigBtn("Limpar pose", Modifier.weight(1f), enabled = r.hasKeyHere(st)) { r.removeKey(st, rigUi) }
        }
        RigBtn("Guardar pose", wide) { r.keyAll(st, rigUi); toast("Pose guardada") }

        if (tutorialOpen) {
            val lesson = lessons[tutorialStep]
            Column(
                Modifier.width(StudioDims.PanelWidth + 40.dp)
                    .clip(RoundedCornerShape(12.dp))
                    .background(StudioColors.Surface2)
                    .border(1.dp, StudioColors.Outline, RoundedCornerShape(12.dp))
                    .padding(12.dp),
                verticalArrangement = Arrangement.spacedBy(8.dp),
            ) {
                Text("GUIA INTERATIVO", style = StudioType.Caption.copy(color = StudioColors.Accent))
                Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    RigBtn("Rigging", Modifier.weight(1f), selected = tutorialTrack == 0) {
                        tutorialTrack = 0; tutorialStep = 0
                    }
                    RigBtn("Animação", Modifier.weight(1f), selected = tutorialTrack == 1) {
                        tutorialTrack = 1; tutorialStep = 0
                    }
                }
                Text("PASSO ${tutorialStep + 1} DE ${lessons.size}", style = StudioType.Caption.copy(color = StudioColors.InkDim))
                Text(lesson.first, style = StudioType.Title.copy(color = StudioColors.Ink))
                Text(lesson.second, style = StudioType.Body.copy(color = StudioColors.Ink))
                Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    RigBtn("Anterior", Modifier.weight(1f), enabled = tutorialStep > 0) {
                        tutorialStep = (tutorialStep - 1).coerceAtLeast(0)
                    }
                    RigBtn(if (tutorialStep == lessons.lastIndex) "Recomeçar" else "Próximo", Modifier.weight(1f)) {
                        tutorialStep = if (tutorialStep == lessons.lastIndex) 0 else tutorialStep + 1
                    }
                }
            }
        }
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
