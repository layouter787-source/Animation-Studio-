package com.animationstudio.ui

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Surface
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.Dialog
import androidx.compose.ui.window.DialogProperties
import com.animationstudio.domain.AssistShape

/**
 * Lista vertical das ferramentas de apoio (traço livre, linha, quadrado, retângulo, círculo, elipse), como no FlipaClip.
 * Escolher uma fecha a lista; [current] null = traço livre. O mesmo botão da régua abre isto.
 */
@Composable
fun AssistPicker(current: AssistShape?, onPick: (AssistShape?) -> Unit, onDismiss: () -> Unit) {
    val shape = RoundedCornerShape(14.dp)
    Dialog(onDismissRequest = onDismiss, properties = DialogProperties(usePlatformDefaultWidth = false)) {
        Surface(color = StudioColors.Surface.copy(alpha = 0.9f), shape = shape, modifier = Modifier.border(1.dp, StudioColors.Outline, shape)) {
            Column(Modifier.padding(8.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
                val items: List<Pair<AssistShape?, Int>> = listOf(
                    null to 0, AssistShape.LINE to 1, AssistShape.SQUARE to 2, AssistShape.RECT to 3, AssistShape.CIRCLE to 4, AssistShape.ELLIPSE to 5,
                )
                for ((s, icon) in items) {
                    val sel = s == current
                    val r = RoundedCornerShape(10.dp)
                    Canvas(
                        Modifier.size(52.dp).clip(r).background(if (sel) StudioColors.Accent else StudioColors.Surface2)
                            .border(1.dp, if (sel) StudioColors.Accent else StudioColors.Outline, r).clickable { onPick(s) }
                    ) { drawAssistIcon(icon, Color.White) }
                }
            }
        }
    }
}

/** Ícone compacto e arredondado de cada ferramenta (0 livre, 1 linha, 2 quadrado, 3 retângulo, 4 círculo, 5 elipse). */
fun androidx.compose.ui.graphics.drawscope.DrawScope.drawAssistIcon(kind: Int, c: Color) {
    val w = size.width
    val st = Stroke(width = w * 0.06f, cap = androidx.compose.ui.graphics.StrokeCap.Round, join = androidx.compose.ui.graphics.StrokeJoin.Round)
    val m = w * 0.28f
    when (kind) {
        0 -> {
            val p = Path().apply {
                moveTo(m, w * 0.55f)
                cubicTo(w * 0.4f, w * 0.25f, w * 0.5f, w * 0.75f, w - m, w * 0.45f)
            }
            drawPath(p, c, style = st)
        }
        1 -> drawLine(c, Offset(m, w - m), Offset(w - m, m), strokeWidth = st.width, cap = st.cap)
        2 -> drawRoundRect(c, Offset(m, m), Size(w - 2 * m, w - 2 * m), CornerRadius(w * 0.03f), style = st)
        3 -> drawRoundRect(c, Offset(w * 0.4f, m), Size(w * 0.2f, w - 2 * m), CornerRadius(w * 0.03f), style = st)
        4 -> drawCircle(c, (w - 2 * m) / 2f, Offset(w / 2f, w / 2f), style = st)
        else -> drawOval(c, Offset(w * 0.4f, m), Size(w * 0.2f, w - 2 * m), style = st)
    }
}
