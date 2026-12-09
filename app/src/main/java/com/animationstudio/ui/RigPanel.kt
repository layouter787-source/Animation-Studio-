package com.animationstudio.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.material3.Slider
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.rotate
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.animationstudio.domain.BoneInfo
import com.animationstudio.domain.NativeRig
import kotlin.math.roundToInt

private const val DEG = 57.29578f
private val EaseNames = listOf("Linear", "Suave", "Parado", "Entra", "Sai")

/** Título de secção, como nas paletas do Harmony. */
@Composable
private fun Section(text: String) {
    Text(text, style = StudioType.Caption.copy(color = StudioColors.Accent), modifier = Modifier.padding(top = 4.dp))
}

/**
 * Linha do tempo dos keyframes do rig: um quadrado por frame, losango azul onde o osso selecionado tem keyframe (sem osso
 * selecionado, onde algum osso tem), "B" no frame de bind e o frame atual realçado. Tocar salta para o frame.
 */
@Composable
private fun KeyStrip(r: RigSession, st: EditorState, version: Int) {
    val frames = st.project.frameCount
    val keys = remember(version, r.selected, frames) { NativeRig.nKeyFrames(r.layer, r.selected).toSet() }
    val bindIdx = RigArt.bindIndex(r.layer, st.project)
    val kinds = remember(version, frames, st.project) { NativeRig.nFrameKinds(r.layer) }
    val cur = st.project.currentFrame
    Row(Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()), horizontalArrangement = Arrangement.spacedBy(2.dp)) {
        for (i in 0 until frames) {
            val shape = RoundedCornerShape(4.dp)
            Box(
                Modifier.width(18.dp).height(28.dp).clip(shape)
                    .background(if (i == cur) StudioColors.Accent.copy(alpha = 0.35f) else StudioColors.Surface2)
                    .border(1.dp, if (i == cur) StudioColors.Accent else StudioColors.Outline, shape)
                    .clickable { st.selectFrame(i) },
                contentAlignment = Alignment.Center,
            ) {
                val kind = if (i < kinds.size) kinds[i].toInt() else 0
                // Barra de baixo: azul = guiado pelos ossos, laranja = desenhado à mão (o rig não atua nesse frame).
                if (kind != 0) Box(
                    Modifier.align(Alignment.BottomCenter).fillMaxWidth().height(3.dp)
                        .background(if (kind == 2) Color(0xFFFFB74D) else Color(0xFF3DA5FF).copy(alpha = 0.6f)),
                )
                if (i in keys) Box(Modifier.size(8.dp).rotate(45f).background(Color(0xFF3DA5FF)))
                else if (i == bindIdx) Text("B", style = StudioType.Caption.copy(fontSize = 9.sp))
            }
        }
    }
}

/** Nome do osso editável no próprio painel. */
@Composable
private fun NameField(info: BoneInfo, r: RigSession, rigUi: RigUi) {
    var text by remember(info.id, r.layer) { mutableStateOf(info.name) }
    val shape = RoundedCornerShape(9.dp)
    Box(
        Modifier.fillMaxWidth().height(36.dp).clip(shape).background(StudioColors.Surface2)
            .border(1.dp, StudioColors.Outline, shape).padding(horizontal = 10.dp),
        contentAlignment = Alignment.CenterStart,
    ) {
        BasicTextField(
            value = text,
            onValueChange = {
                val t = it.replace('\n', ' ').take(40)
                text = t
                if (t.isNotBlank() && NativeRig.renameBone(r.layer, info.id, t.trim())) r.bump(rigUi)
            },
            singleLine = true,
            textStyle = StudioType.Label.copy(color = StudioColors.Ink),
            cursorBrush = SolidColor(StudioColors.Accent),
        )
    }
}

/** Painel do rigging (estilo Harmony/ToonSquid): ferramentas, opções por ferramenta, keyframes, propriedades do osso e hierarquia. */
@Composable
internal fun RigPanel(r: RigSession, rigUi: RigUi, st: EditorState, toast: (String) -> Unit) {
    val gap = StudioDims.Gap
    val wide = Modifier.width(StudioDims.PanelWidth + 40.dp)
    val version = r.version
    val bones = NativeRig.bones(r.layer)
    val info = bones.firstOrNull { it.id == r.selected }
    val atBind = r.atBind(st)
    val frameNo = st.project.currentFrame + 1
    val fx = RigArt.fx
    Column(
        Modifier.width(StudioDims.PanelWidth + 56.dp).studioCard(12.dp).padding(StudioDims.Pad),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.spacedBy(gap),
    ) {
        Text("RIGGING", style = StudioType.Caption.copy(color = StudioColors.Accent))
        Text(
            if (RigArt.bindOf(r.layer) == null) "Sem ossos ainda" else if (atBind) "Frame $frameNo · REPOUSO (bind)" else "Frame $frameNo · animação",
            style = StudioType.Label.copy(fontSize = 11.sp), modifier = wide,
        )
        Row(wide, horizontalArrangement = Arrangement.spacedBy(gap)) {
            RigBtn(if (fx) "FX ligado" else "FX desligado", Modifier.weight(1f), selected = fx) { RigArt.setFx(!fx); r.version++ }
            RigBtn("Ir ao bind", Modifier.weight(1f), enabled = RigArt.bindIndex(r.layer, st.project) >= 0 && !atBind) { r.goToBind(st) }
        }

        Section("FERRAMENTAS")
        Row(wide, horizontalArrangement = Arrangement.spacedBy(gap)) {
            RigBtn("Osso", Modifier.weight(1f), selected = r.tool == RigTool.BONE) { r.selectTool(RigTool.BONE, st, toast) }
            RigBtn("Transformar", Modifier.weight(1f), selected = r.tool == RigTool.POSE) { r.selectTool(RigTool.POSE, st, toast) }
        }
        Row(wide, horizontalArrangement = Arrangement.spacedBy(gap)) {
            RigBtn("Pesos", Modifier.weight(1f), selected = r.tool == RigTool.WEIGHT, enabled = r.selected >= 0) { r.selectTool(RigTool.WEIGHT, st, toast) }
            RigBtn("IK", Modifier.weight(1f), selected = r.tool == RigTool.IK, enabled = r.selected >= 0) { r.selectTool(RigTool.IK, st, toast) }
        }
        when (r.tool) {
            RigTool.BONE -> {
                Text(
                    if (r.selected >= 0) "Arraste para criar um osso ligado ao selecionado. Toque no vazio para largar a seleção."
                    else "Arraste no desenho para criar um osso raiz. Cada osso novo liga-se ao selecionado.",
                    style = StudioType.Caption, modifier = wide,
                )
                RigBtn(if (r.attachTip) "Novo osso: na ponta do pai" else "Novo osso: na base do pai", wide) { r.attachTip = !r.attachTip }
            }
            RigTool.POSE -> {
                Text(
                    "Arraste um osso para o rodar. A base da raiz move o esqueleto todo. Cada pose fica guardada como keyframe neste frame.",
                    style = StudioType.Caption, modifier = wide,
                )
                RigBtn(if (r.stretch) "Ponta: roda e estica" else "Ponta: só roda", wide, selected = r.stretch) { r.stretch = !r.stretch; r.version++ }
            }
            RigTool.WEIGHT -> {
                Text("Pinte a influência do osso selecionado sobre o desenho.", style = StudioType.Caption, modifier = wide)
                Text("Raio: ${r.weightRadius.roundToInt()} px", style = StudioType.Caption, modifier = wide)
                Slider(value = r.weightRadius, onValueChange = { r.weightRadius = it }, valueRange = 8f..180f, modifier = wide)
                Text("Força: ${(r.weightValue * 100).roundToInt()}%", style = StudioType.Caption, modifier = wide)
                Slider(value = r.weightValue, onValueChange = { r.weightValue = it }, valueRange = 0.05f..1f, modifier = wide)
                Row(wide, horizontalArrangement = Arrangement.spacedBy(gap)) {
                    RigBtn("Pintar", Modifier.weight(1f), selected = !r.weightErase) { r.weightErase = false }
                    RigBtn("Apagar", Modifier.weight(1f), selected = r.weightErase) { r.weightErase = true }
                }
                RigBtn("Limpar pesos do osso", wide) { NativeRig.nClearWeights(r.layer, r.selected); r.bump(rigUi) }
            }
            RigTool.IK -> {
                Text("Arraste a ponta do osso: a cadeia de ossos acima dele segue-a.", style = StudioType.Caption, modifier = wide)
                Text("Ossos na cadeia: ${r.ikChain}", style = StudioType.Caption, modifier = wide)
                Row(wide, horizontalArrangement = Arrangement.spacedBy(gap)) {
                    for (n in 2..5) RigBtn("$n", Modifier.weight(1f), selected = r.ikChain == n) { r.ikChain = n; r.version++ }
                }
                RigBtn(if (r.bendSign > 0) "Dobra (esticado): lado A" else "Dobra (esticado): lado B", wide) { r.bendSign = -r.bendSign }
            }
        }

        Section("KEYFRAMES")
        KeyStrip(r, st, version)
        Row(wide, horizontalArrangement = Arrangement.spacedBy(gap)) {
            RigBtn("Key (todos)", Modifier.weight(1f), enabled = !atBind) {
                if (r.keyAll(st, rigUi)) toast("Pose guardada no frame $frameNo")
            }
            RigBtn("Limpar pose", Modifier.weight(1f), enabled = !atBind) {
                if (r.resetPose(st, rigUi)) toast("Pose do frame $frameNo apagada") else toast("Este frame não tem keyframes")
            }
        }
        Row(wide, horizontalArrangement = Arrangement.spacedBy(gap)) {
            RigBtn("Copiar anterior", Modifier.weight(1f), enabled = !atBind && st.project.currentFrame > 0) {
                if (r.copyPrevious(st, rigUi)) toast("Pose do frame anterior copiada") else toast("Nada para copiar")
            }
            RigBtn("Tirar key", Modifier.weight(1f), enabled = r.hasKeyHere(st)) { r.removeKey(st, rigUi) }
        }
        if (info != null && r.hasKeyHere(st)) {
            Text("Curva até ao próximo keyframe", style = StudioType.Caption, modifier = wide)
            val cur = NativeRig.nEaseAt(r.layer, info.id, st.project.currentFrame)
            Row(wide, horizontalArrangement = Arrangement.spacedBy(2.dp)) {
                for ((i, n) in EaseNames.withIndex()) {
                    RigBtn(n, Modifier.weight(1f), selected = cur == i) {
                        if (NativeRig.nSetEase(r.layer, info.id, st.project.currentFrame, i)) r.bump(rigUi)
                    }
                }
            }
        }

        if (info != null) {
            Section("OSSO SELECIONADO")
            NameField(info, r, rigUi)
            val minDeg = (info.minRot * DEG).roundToInt().coerceIn(-180, 0)
            val maxDeg = (info.maxRot * DEG).roundToInt().coerceIn(0, 180)
            Text("Rotação mínima: $minDeg°", style = StudioType.Caption, modifier = wide)
            Slider(
                value = minDeg.toFloat(),
                onValueChange = { if (NativeRig.nSetLimits(r.layer, info.id, it.roundToInt() / DEG, info.maxRot)) { r.version++; RigArt.touch() } },
                onValueChangeFinished = { r.bump(rigUi) },
                valueRange = -180f..0f, modifier = wide,
            )
            Text("Rotação máxima: $maxDeg°", style = StudioType.Caption, modifier = wide)
            Slider(
                value = maxDeg.toFloat(),
                onValueChange = { if (NativeRig.nSetLimits(r.layer, info.id, info.minRot, it.roundToInt() / DEG)) { r.version++; RigArt.touch() } },
                onValueChangeFinished = { r.bump(rigUi) },
                valueRange = 0f..180f, modifier = wide,
            )
            if (!atBind) {
                val pf = RigArt.poseIndex(r.layer, st.project)
                val sc = NativeRig.nStretchAt(r.layer, info.id, pf)
                Text("Esticar: ${(sc * 100).roundToInt()}%", style = StudioType.Caption, modifier = wide)
                Slider(
                    value = sc.coerceIn(0.2f, 4f),
                    onValueChange = { if (NativeRig.nSetStretch(r.layer, info.id, pf, it)) { r.version++; RigArt.touch() } },
                    onValueChangeFinished = { r.bump(rigUi) },
                    valueRange = 0.2f..4f, modifier = wide,
                )
            }
            Text(if (info.influence <= 0f) "Influência: automática" else "Influência: ${info.influence.roundToInt()} px", style = StudioType.Caption, modifier = wide)
            Slider(
                value = info.influence.coerceIn(0f, 400f),
                onValueChange = { if (NativeRig.nSetInfluenceRadius(r.layer, info.id, it.roundToInt().toFloat())) { r.version++; RigArt.touch() } },
                onValueChangeFinished = { r.bump(rigUi) },
                valueRange = 0f..400f, modifier = wide,
            )
            Row(wide, horizontalArrangement = Arrangement.spacedBy(gap)) {
                RigBtn(if (r.pickingParent) "Toque no pai…" else "Escolher pai", Modifier.weight(1f), selected = r.pickingParent) { r.pickingParent = !r.pickingParent }
                RigBtn("Tornar raiz", Modifier.weight(1f), enabled = info.parent >= 0) {
                    if (NativeRig.nSetParent(r.layer, info.id, -1, true)) r.bump(rigUi)
                }
            }
            if (info.parent >= 0) {
                RigBtn(if (info.atTip) "Ligado à ponta do pai" else "Ligado à base do pai", wide) {
                    if (NativeRig.nSetParent(r.layer, info.id, info.parent, !info.atTip)) r.bump(rigUi) else toast("Não foi possível mudar a ligação")
                }
            }
            RigBtn("Apagar osso", wide) { r.deleteSelected(rigUi) }
        }

        Section("HIERARQUIA")
        if (bones.isEmpty()) Text("Ainda não há ossos", style = StudioType.Caption, modifier = wide)
        else {
            val depth = HashMap<Int, Int>()
            for (b in bones) depth[b.id] = if (b.parent < 0) 0 else (depth[b.parent] ?: 0) + 1
            for (b in bones) {
                val d = depth[b.id] ?: 0
                val sel = b.id == r.selected
                val shape = RoundedCornerShape(7.dp)
                Box(
                    Modifier.fillMaxWidth().height(30.dp).clip(shape)
                        .background(if (sel) StudioColors.Accent.copy(alpha = 0.3f) else StudioColors.Surface2)
                        .border(1.dp, if (sel) StudioColors.Accent else StudioColors.Outline, shape)
                        .clickable { r.selected = b.id; r.version++ }
                        .padding(start = (8 + 12 * d).dp, end = 6.dp),
                    contentAlignment = Alignment.CenterStart,
                ) {
                    Text((if (d > 0) "└ " else "") + b.name, style = StudioType.Label.copy(fontSize = 11.sp), maxLines = 1)
                }
            }
        }

        Text("Modo: ${rigUi.label()}", style = StudioType.Caption.copy(color = Color(rigUi.color)), modifier = wide)
        RigBtn("Mudar modo do layer", wide) { toast(rigUi.cycle(st.activeLayerId)) }
        RigBtn("Fechar", wide, selected = true) { r.close() }
    }
}
