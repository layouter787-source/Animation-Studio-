package com.animationstudio.ui

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsPressedAsState
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Check
import androidx.compose.material.icons.filled.Visibility
import androidx.compose.material3.Text
import androidx.compose.material3.Icon
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.animationstudio.domain.CameraEase
import com.animationstudio.domain.CameraField
import kotlinx.coroutines.delay
import kotlin.math.roundToInt

/** Botão compacto e arredondado do painel. */
@Composable
private fun CamButton(
    modifier: Modifier = Modifier,
    selected: Boolean = false,
    enabled: Boolean = true,
    onClick: () -> Unit,
    content: @Composable (Color) -> Unit,
) {
    val shape = RoundedCornerShape(8.dp)
    Box(
        modifier.height(30.dp).clip(shape)
            .background(if (selected) StudioColors.Accent else StudioColors.Surface.copy(alpha = 0.9f))
            .border(1.dp, if (selected) StudioColors.Accent else StudioColors.Outline, shape)
            .clickable(enabled = enabled, onClick = onClick),
        contentAlignment = Alignment.Center,
    ) { content(if (selected) Color.White else if (enabled) StudioColors.Ink else StudioColors.InkDim) }
}

private fun fieldLabel(f: CameraField): String = when (f) {
    CameraField.X -> "X"
    CameraField.Y -> "Y"
    CameraField.ROTATE -> "Rodar"
    CameraField.SCALE -> "Escala"
}

private fun fieldText(f: CameraField, v: Float): String = when (f) {
    CameraField.X, CameraField.Y -> "${v.roundToInt()} px"
    CameraField.ROTATE -> "${v.roundToInt()}°"
    CameraField.SCALE -> "${v.roundToInt()}%"
}

/** Passo de um toque: 1 px, 1°, 1%. Segurar a seta repete e acelera. */
@Composable
private fun StepArrow(label: String, enabled: Boolean, onStep: (Int) -> Unit) {
    val source = remember { MutableInteractionSource() }
    val pressed by source.collectIsPressedAsState()
    val step by rememberUpdatedState(onStep)
    LaunchedEffect(pressed) {
        if (!pressed) return@LaunchedEffect
        var n = 0
        step(1)
        delay(380)
        while (true) {
            n++
            step(if (n > 24) 10 else if (n > 10) 4 else 1)
            delay(60)
        }
    }
    val shape = RoundedCornerShape(8.dp)
    Box(
        Modifier.size(width = 30.dp, height = 30.dp).clip(shape)
            .background(StudioColors.Surface.copy(alpha = 0.9f)).border(1.dp, StudioColors.Outline, shape)
            .clickable(interactionSource = source, indication = null, enabled = enabled) {},
        contentAlignment = Alignment.Center,
    ) { Text(label, style = StudioType.Number.copy(fontSize = 15.sp, color = if (enabled) StudioColors.Ink else StudioColors.InkDim)) }
}

/** Uma linha "‹  Nome: valor  ›". */
@Composable
private fun CamStepper(field: CameraField, value: Float, onDelta: (CameraField, Float) -> Unit) {
    Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(3.dp), verticalAlignment = Alignment.CenterVertically) {
        StepArrow("‹", true) { n -> onDelta(field, -n.toFloat()) }
        Box(Modifier.weight(1f).height(30.dp), contentAlignment = Alignment.Center) {
            Text(
                "${fieldLabel(field)}: ${fieldText(field, value)}",
                style = StudioType.Number.copy(fontSize = 12.sp, color = StudioColors.Ink, textAlign = TextAlign.Center),
            )
        }
        StepArrow("›", true) { n -> onDelta(field, n.toFloat()) }
    }
}

/** Mini-gráfico da curva de easing (calculada no C++). */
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
    CameraEase.LINEAR, CameraEase.EASE_IN, CameraEase.EASE_OUT, CameraEase.EASE_IN_OUT, CameraEase.HOLD,
)

/**
 * Painel da câmera, como no Rough Animator: criar/apagar/copiar/colar keyframe, quatro valores com setas (X, Y, rodar, escala),
 * duas curvas de movimento (linear e suave) e o ver pela câmera. O enquadramento também se mexe direto na folha: arrastar move,
 * os cantos esticam (escala) e as setas curvas fora dos cantos rodam. "Mais" abre o resto: trajetória curva, voltas, tremor,
 * outras curvas, repor e gravar o movimento. Os cálculos são todos no C++.
 */
@Composable
internal fun CameraPanel(
    hasKey: Boolean,
    values: (CameraField) -> Float,
    viewThroughCamera: Boolean,
    ease: Int,
    smooth: Boolean,
    turns: Int,
    shakeLevel: Int,
    recording: Boolean,
    canPaste: Boolean,
    onAddKey: () -> Unit,
    onDeleteKey: () -> Unit,
    onCopyKey: () -> Unit,
    onPasteKey: () -> Unit,
    onDelta: (CameraField, Float) -> Unit,
    onToggleView: () -> Unit,
    onEase: (Int) -> Unit,
    onSmooth: () -> Unit,
    onTurns: (Int) -> Unit,
    onShake: () -> Unit,
    onReset: () -> Unit,
    onRecord: () -> Unit,
    onClose: () -> Unit,
    modifier: Modifier = Modifier,
) {
    var more by remember { mutableStateOf(false) }
    Column(
        modifier.width(188.dp).studioCard(12.dp).padding(6.dp),
        verticalArrangement = Arrangement.spacedBy(3.dp),
    ) {
        Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
            Text("Câmera", style = StudioType.Caption.copy(fontSize = 11.sp, color = StudioColors.Ink), modifier = Modifier.weight(1f).padding(start = 4.dp))
            CamButton(Modifier.width(34.dp), selected = viewThroughCamera, onClick = onToggleView) {
                Icon(Icons.Default.Visibility, "Ver pela câmera", tint = it, modifier = Modifier.size(17.dp))
            }
            Box(Modifier.width(3.dp))
            CamButton(Modifier.width(34.dp), selected = true, onClick = onClose) {
                Icon(Icons.Default.Check, "Concluir", tint = Color.White, modifier = Modifier.size(17.dp))
            }
        }
        Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(3.dp)) {
            CamButton(Modifier.weight(1f), enabled = !hasKey, onClick = onAddKey) { Text("Criar chave", style = StudioType.Caption.copy(fontSize = 9.sp, color = it)) }
            CamButton(Modifier.weight(1f), enabled = hasKey, onClick = onDeleteKey) { Text("Apagar chave", style = StudioType.Caption.copy(fontSize = 9.sp, color = if (hasKey) StudioColors.Danger else it)) }
        }
        Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(3.dp)) {
            CamButton(Modifier.weight(1f), enabled = hasKey, onClick = onCopyKey) { Text("Copiar", style = StudioType.Caption.copy(fontSize = 9.sp, color = it)) }
            CamButton(Modifier.weight(1f), enabled = canPaste, onClick = onPasteKey) { Text("Colar", style = StudioType.Caption.copy(fontSize = 9.sp, color = it)) }
        }
        for (f in CameraField.values()) CamStepper(f, values(f), onDelta)
        Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(3.dp)) {
            CamButton(Modifier.weight(1f), selected = hasKey && ease == CameraEase.LINEAR, enabled = hasKey, onClick = { onEase(CameraEase.LINEAR) }) { EaseIcon(CameraEase.LINEAR, it) }
            CamButton(Modifier.weight(1f), selected = hasKey && ease == CameraEase.EASE_IN_OUT, enabled = hasKey, onClick = { onEase(CameraEase.EASE_IN_OUT) }) { EaseIcon(CameraEase.EASE_IN_OUT, it) }
            CamButton(Modifier.weight(1f), selected = more, onClick = { more = !more }) { Text("Mais", style = StudioType.Caption.copy(fontSize = 9.sp, color = it)) }
        }
        if (more) {
            if (hasKey) {
                Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(3.dp)) {
                    for (e in easeOptions.filter { it != CameraEase.LINEAR && it != CameraEase.EASE_IN_OUT }) {
                        CamButton(Modifier.weight(1f), selected = ease == e, onClick = { onEase(e) }) { EaseIcon(e, it) }
                    }
                }
                Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(3.dp), verticalAlignment = Alignment.CenterVertically) {
                    CamButton(Modifier.weight(1f), selected = smooth, onClick = onSmooth) { PathIcon(smooth, it) }
                    CamButton(Modifier.weight(1f), onClick = { onTurns(-1) }) { Text("−↻", style = StudioType.Number.copy(fontSize = 12.sp, color = it)) }
                    Box(Modifier.weight(0.8f).height(30.dp), contentAlignment = Alignment.Center) {
                        Text(if (turns == 0) "0" else "${turns}x", style = StudioType.Number.copy(fontSize = 12.sp, color = if (turns != 0) StudioColors.Amber else StudioColors.InkDim))
                    }
                    CamButton(Modifier.weight(1f), onClick = { onTurns(1) }) { Text("+↻", style = StudioType.Number.copy(fontSize = 12.sp, color = it)) }
                }
                Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(3.dp)) {
                    CamButton(Modifier.weight(1f), selected = shakeLevel > 0, onClick = onShake) {
                        Text(if (shakeLevel == 0) "Tremor" else "Tremor ${"~".repeat(shakeLevel)}", style = StudioType.Caption.copy(fontSize = 9.sp, color = it))
                    }
                    CamButton(Modifier.weight(1f), onClick = onReset) { Text("Repor", style = StudioType.Caption.copy(fontSize = 9.sp, color = it)) }
                }
            }
            CamButton(Modifier.fillMaxWidth(), selected = recording, onClick = onRecord) {
                Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(5.dp)) {
                    Box(Modifier.size(10.dp).clip(CircleShape).background(if (recording) Color.White else StudioColors.Danger))
                    Text(if (recording) "Parar gravação" else "Gravar movimento", style = StudioType.Caption.copy(fontSize = 9.sp, color = it))
                }
            }
        }
    }
}
