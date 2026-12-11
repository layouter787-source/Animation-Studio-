package com.animationstudio.ui

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Add
import androidx.compose.material.icons.filled.Check
import androidx.compose.material.icons.filled.Delete
import androidx.compose.material.icons.filled.Visibility
import androidx.compose.material3.Icon
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.animationstudio.domain.CameraChannel
import com.animationstudio.domain.CameraEase

/** Botão compacto e arredondado do painel (mesma medida em todos). */
@Composable
private fun CamChip(
    modifier: Modifier = Modifier,
    selected: Boolean = false,
    enabled: Boolean = true,
    onClick: () -> Unit,
    content: @Composable (Color) -> Unit,
) {
    val shape = RoundedCornerShape(10.dp)
    Box(
        modifier.size(width = 40.dp, height = 36.dp).clip(shape)
            .background(if (selected) StudioColors.Accent else StudioColors.Surface.copy(alpha = 0.9f))
            .border(1.dp, if (selected) StudioColors.Accent else StudioColors.Outline, shape)
            .clickable(enabled = enabled, onClick = onClick),
        contentAlignment = Alignment.Center,
    ) { content(if (selected) Color.White else if (enabled) StudioColors.Ink else StudioColors.InkDim) }
}

/** Mini-gráfico da curva de easing (calculada no C++), para os botões de interpolação. */
@Composable
private fun EaseIcon(ease: Int, tint: Color) {
    Canvas(Modifier.size(20.dp)) {
        val pad = 3.dp.toPx()
        val w = size.width - pad * 2
        val h = size.height - pad * 2
        val path = Path()
        if (ease == CameraEase.HOLD) {
            path.moveTo(pad, size.height - pad)
            path.lineTo(pad + w, size.height - pad)
            path.lineTo(pad + w, pad)
        } else {
            val n = 16
            for (i in 0..n) {
                val t = i / n.toFloat()
                val y = CameraEase.value(ease, t).coerceIn(-0.2f, 1.2f)
                val p = Offset(pad + w * t, pad + h * (1f - y))
                if (i == 0) path.moveTo(p.x, p.y) else path.lineTo(p.x, p.y)
            }
        }
        drawPath(path, tint, style = Stroke(width = 2.dp.toPx(), cap = StrokeCap.Round))
    }
}

/** Ícone da trajetória: reta ou curva suave entre dois pontos. */
@Composable
private fun PathIcon(smooth: Boolean, tint: Color) {
    Canvas(Modifier.size(20.dp)) {
        val a = Offset(3.dp.toPx(), size.height - 4.dp.toPx())
        val b = Offset(size.width - 3.dp.toPx(), 4.dp.toPx())
        val path = Path()
        path.moveTo(a.x, a.y)
        if (smooth) path.cubicTo(a.x, b.y, b.x, a.y, b.x, b.y) else path.lineTo(b.x, b.y)
        drawPath(path, tint, style = Stroke(width = 2.dp.toPx(), cap = StrokeCap.Round))
        drawCircle(tint, 2.5.dp.toPx(), a)
        drawCircle(tint, 2.5.dp.toPx(), b)
    }
}

private val easeOptions = listOf(
    CameraEase.LINEAR to "Linear",
    CameraEase.EASE_IN to "Arranque suave",
    CameraEase.EASE_OUT to "Chegada suave",
    CameraEase.EASE_IN_OUT to "Suave nos dois lados",
    CameraEase.HOLD to "Parado até ao próximo",
)

/**
 * Painel do modo câmera. A câmera é um enquadramento que se move, amplia e roda sobre a folha; cada keyframe descreve o
 * troço que sai dele (interpolação, trajetória reta ou curva, voltas de rotação, tremor). Um dedo move, dois dedos ampliam e
 * rodam; mexer cria ou atualiza o keyframe do frame atual. O botão vermelho grava os movimentos enquanto a animação toca
 * (modo Perform); no fim a gravação é suavizada e simplificada em keyframes editáveis. Os cálculos são todos no C++.
 */
@Composable
internal fun CameraPanel(
    hasKey: Boolean,
    zoomPercent: Int,
    viewThroughCamera: Boolean,
    ease: Int,
    smooth: Boolean,
    turns: Int,
    shakeLevel: Int,
    channels: Int,
    cycle: Boolean,
    recording: Boolean,
    onAddKey: () -> Unit,
    onDeleteKey: () -> Unit,
    onToggleView: () -> Unit,
    onEase: (Int) -> Unit,
    onSmooth: () -> Unit,
    onTurns: (Int) -> Unit,
    onShake: () -> Unit,
    onChannel: (Int) -> Unit,
    onCycle: () -> Unit,
    onReset: () -> Unit,
    onRecord: () -> Unit,
    onClose: () -> Unit,
    modifier: Modifier = Modifier,
) {
    Column(modifier.studioCard(12.dp).padding(3.dp), verticalArrangement = Arrangement.spacedBy(3.dp), horizontalAlignment = Alignment.CenterHorizontally) {
        Row(horizontalArrangement = Arrangement.spacedBy(3.dp), verticalAlignment = Alignment.CenterVertically) {
            Box(Modifier.padding(horizontal = 8.dp)) {
                Text("$zoomPercent%", style = StudioType.Number.copy(fontSize = 13.sp, color = if (hasKey) StudioColors.Amber else StudioColors.Ink))
            }
            CamChip(selected = hasKey, onClick = onAddKey) { Icon(Icons.Default.Add, "Criar keyframe", tint = it, modifier = Modifier.size(20.dp)) }
            CamChip(onClick = onDeleteKey) { Icon(Icons.Default.Delete, "Apagar keyframe", tint = if (hasKey) StudioColors.Danger else StudioColors.InkDim, modifier = Modifier.size(18.dp)) }
            CamChip(selected = recording, onClick = onRecord) {
                Box(Modifier.size(14.dp).clip(CircleShape).background(if (recording) Color.White else StudioColors.Danger))
            }
            CamChip(selected = viewThroughCamera, onClick = onToggleView) { Icon(Icons.Default.Visibility, "Ver pela câmera", tint = it, modifier = Modifier.size(18.dp)) }
            CamChip(selected = true, onClick = onClose) { Icon(Icons.Default.Check, "Concluir", tint = Color.White, modifier = Modifier.size(18.dp)) }
        }
        if (hasKey && !recording) {
            Row(horizontalArrangement = Arrangement.spacedBy(3.dp), verticalAlignment = Alignment.CenterVertically) {
                for ((e, _) in easeOptions) {
                    CamChip(selected = ease == e, onClick = { onEase(e) }) { EaseIcon(e, it) }
                }
            }
            Row(horizontalArrangement = Arrangement.spacedBy(3.dp), verticalAlignment = Alignment.CenterVertically) {
                CamChip(selected = smooth, onClick = onSmooth) { PathIcon(smooth, it) }
                CamChip(onClick = { onTurns(-1) }) { Text("−↻", style = StudioType.Number.copy(fontSize = 13.sp, color = it)) }
                Box(Modifier.size(width = 34.dp, height = 36.dp), contentAlignment = Alignment.Center) {
                    Text(if (turns == 0) "0" else "${turns}x", style = StudioType.Number.copy(fontSize = 13.sp, color = if (turns != 0) StudioColors.Amber else StudioColors.InkDim))
                }
                CamChip(onClick = { onTurns(1) }) { Text("+↻", style = StudioType.Number.copy(fontSize = 13.sp, color = it)) }
                CamChip(selected = shakeLevel > 0, onClick = onShake) {
                    Text(if (shakeLevel == 0) "~" else "~".repeat(shakeLevel), style = StudioType.Number.copy(fontSize = 14.sp, color = it))
                }
                CamChip(onClick = onReset) { Text("1:1", style = StudioType.Number.copy(fontSize = 12.sp, color = it)) }
            }
            // Canais deste keyframe: o que ele fixa. Zoom e rotação podem ter chaves em frames diferentes dos da posição.
            Row(horizontalArrangement = Arrangement.spacedBy(3.dp), verticalAlignment = Alignment.CenterVertically) {
                CamChip(selected = channels and CameraChannel.POS != 0, onClick = { onChannel(CameraChannel.POS) }) { Text("XY", style = StudioType.Number.copy(fontSize = 12.sp, color = it)) }
                CamChip(selected = channels and CameraChannel.ZOOM != 0, onClick = { onChannel(CameraChannel.ZOOM) }) { Text("Z", style = StudioType.Number.copy(fontSize = 12.sp, color = it)) }
                CamChip(selected = channels and CameraChannel.ROT != 0, onClick = { onChannel(CameraChannel.ROT) }) { Text("R", style = StudioType.Number.copy(fontSize = 12.sp, color = it)) }
                CamChip(selected = cycle, onClick = onCycle) { Text("∞", style = StudioType.Number.copy(fontSize = 15.sp, color = it)) }
            }
        }
    }
}
