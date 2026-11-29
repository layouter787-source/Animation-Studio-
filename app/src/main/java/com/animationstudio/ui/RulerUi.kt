package com.animationstudio.ui

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.border
import androidx.compose.foundation.gestures.detectDragGestures
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.PathEffect
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.IntSize
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.window.Dialog
import androidx.compose.ui.window.DialogProperties
import com.animationstudio.domain.AssistShape
import com.animationstudio.domain.Guide
import com.animationstudio.domain.GuideKind
import com.animationstudio.domain.Point
import kotlin.math.PI
import kotlin.math.abs
import kotlin.math.atan2
import kotlin.math.cos
import kotlin.math.hypot
import kotlin.math.max
import kotlin.math.min
import kotlin.math.roundToInt
import kotlin.math.sin

// Régua e ferramentas de apoio: um só botão. Toque = escolher (a régua aparece logo no meio do ecrã, pronta a usar);
// toque longo = desligar tudo. Com uma régua ligada aparecem o cadeado (o traço segue a régua ou fica livre) e as pegas
// para mover, rodar e esticar. A geometria (ponto mais próximo, espelho, formas) é do C++; aqui só interface.

private fun EditorState.rulerActive(): Boolean = assistShape != null || guide != null || mirrorGuide != null

/** Botão da régua (e, com régua ligada, o cadeado e o número de cópias da simetria). Fica num canto da folha. */
@Composable
internal fun RulerControls(st: EditorState, onOpen: () -> Unit, modifier: Modifier = Modifier) {
    Column(modifier, verticalArrangement = Arrangement.spacedBy(6.dp), horizontalAlignment = Alignment.CenterHorizontally) {
        if (st.guide != null) {
            FloatingCell(selected = st.guideSnap, onClick = { st.guideSnap = !st.guideSnap }) {
                Canvas(Modifier.size(20.dp)) { drawLockIcon(it, st.guideSnap) }
            }
        }
        if (st.mirrorGuide != null) {
            FloatingCell(onClick = {
                val g = st.mirrorGuide
                if (g != null) {
                    val order = intArrayOf(2, 3, 4, 6, 8)
                    val i = order.indexOf(g.count).let { if (it < 0) 0 else (it + 1) % order.size }
                    st.mirrorGuide = g.copy(count = order[i])
                }
            }) { Text("${st.mirrorGuide?.count ?: 2}×", style = StudioType.Label.copy(fontSize = 11.sp, color = it), maxLines = 1) }
        }
        Box(Modifier.studioGlow(12.dp).padding(3.dp)) {
            ToolCell(
                selected = st.rulerActive(), onClick = onOpen,
                onLongClick = { st.assistShape = null; st.guide = null; st.mirrorGuide = null },
            ) { Canvas(Modifier.size(20.dp)) { drawRulerIcon(RulerIcon.RULER, it) } }
        }
    }
}

private enum class RulerIcon { RULER, LINE, ELLIPSE, RECT, MIRROR, RADIAL, OFF }

private fun DrawScope.drawRulerIcon(k: RulerIcon, c: Color) {
    val w = size.width
    val sw = w * 0.085f
    val st = Stroke(width = sw, cap = StrokeCap.Round)
    val dashEffect = PathEffect.dashPathEffect(floatArrayOf(sw * 2f, sw * 2.2f))
    when (k) {
        RulerIcon.RULER -> {
            val a = Offset(w * 0.16f, w * 0.72f)
            val b = Offset(w * 0.72f, w * 0.16f)
            drawLine(c, a, b, strokeWidth = w * 0.22f, cap = StrokeCap.Round)
            val dx = b.x - a.x
            val dy = b.y - a.y
            for (i in 1..4) {
                val t = i / 5f
                val p = Offset(a.x + dx * t, a.y + dy * t)
                drawLine(Color(0xFF1B2230).copy(alpha = 0.75f), p, Offset(p.x - w * 0.06f, p.y - w * 0.06f), strokeWidth = sw * 0.7f, cap = StrokeCap.Round)
            }
        }
        RulerIcon.LINE -> drawLine(c, Offset(w * 0.18f, w * 0.78f), Offset(w * 0.82f, w * 0.22f), strokeWidth = sw, cap = StrokeCap.Round)
        RulerIcon.ELLIPSE -> drawOval(c, Offset(w * 0.14f, w * 0.28f), androidx.compose.ui.geometry.Size(w * 0.72f, w * 0.44f), style = st)
        RulerIcon.RECT -> drawRoundRect(
            c, Offset(w * 0.16f, w * 0.26f), androidx.compose.ui.geometry.Size(w * 0.68f, w * 0.48f),
            androidx.compose.ui.geometry.CornerRadius(w * 0.05f), style = st,
        )
        RulerIcon.MIRROR -> {
            drawLine(c, Offset(w * 0.5f, w * 0.12f), Offset(w * 0.5f, w * 0.88f), strokeWidth = sw, cap = StrokeCap.Round, pathEffect = dashEffect)
            drawLine(c, Offset(w * 0.12f, w * 0.5f), Offset(w * 0.36f, w * 0.5f), strokeWidth = sw, cap = StrokeCap.Round)
            drawLine(c, Offset(w * 0.64f, w * 0.5f), Offset(w * 0.88f, w * 0.5f), strokeWidth = sw, cap = StrokeCap.Round)
        }
        RulerIcon.RADIAL -> for (i in 0 until 3) {
            val a = i * PI.toFloat() / 3f - PI.toFloat() / 2f
            val dx = cos(a) * w * 0.36f
            val dy = sin(a) * w * 0.36f
            drawLine(c, Offset(w / 2f - dx, w / 2f - dy), Offset(w / 2f + dx, w / 2f + dy), strokeWidth = sw, cap = StrokeCap.Round)
        }
        RulerIcon.OFF -> {
            drawLine(c, Offset(w * 0.24f, w * 0.24f), Offset(w * 0.76f, w * 0.76f), strokeWidth = sw, cap = StrokeCap.Round)
            drawLine(c, Offset(w * 0.76f, w * 0.24f), Offset(w * 0.24f, w * 0.76f), strokeWidth = sw, cap = StrokeCap.Round)
        }
    }
}

private fun DrawScope.drawLockIcon(c: Color, locked: Boolean) {
    val w = size.width
    val sw = w * 0.09f
    drawRoundRect(
        c, Offset(w * 0.25f, w * 0.46f), androidx.compose.ui.geometry.Size(w * 0.5f, w * 0.38f),
        androidx.compose.ui.geometry.CornerRadius(w * 0.06f),
    )
    val left = w * 0.33f
    val right = w * 0.67f
    val top = w * 0.14f
    drawLine(c, Offset(left, w * 0.46f), Offset(left, top + w * 0.12f), strokeWidth = sw, cap = StrokeCap.Round)
    drawArc(
        c, 180f, 180f, false, Offset(left, top), androidx.compose.ui.geometry.Size(right - left, w * 0.24f),
        style = Stroke(width = sw, cap = StrokeCap.Round),
    )
    if (locked) drawLine(c, Offset(right, w * 0.46f), Offset(right, top + w * 0.12f), strokeWidth = sw, cap = StrokeCap.Round)
}

/** Lista de escolha: à esquerda as ferramentas de apoio (formas), à direita as réguas. Escolher fecha e liga logo. */
@Composable
internal fun RulerPicker(st: EditorState, canvas: IntSize, onDismiss: () -> Unit) {
    val shape = RoundedCornerShape(14.dp)
    fun place(kind: GuideKind, count: Int = 2): Guide {
        val c = st.view.screenToProject(Point(canvas.width / 2f, canvas.height / 2f))
        val a = max(40f, min(canvas.width, canvas.height) * 0.28f / st.view.scale)
        return Guide(kind, c.x, c.y, a, a * 0.6f, 0f, count)
    }
    Dialog(onDismissRequest = onDismiss, properties = DialogProperties(usePlatformDefaultWidth = false)) {
        Surface(color = StudioColors.Surface.copy(alpha = 0.92f), shape = shape, modifier = Modifier.border(1.dp, StudioColors.Outline, shape)) {
            Row(Modifier.padding(8.dp), horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                Column(verticalArrangement = Arrangement.spacedBy(4.dp)) {
                    Text("APOIO", style = StudioType.Caption.copy(fontSize = 9.sp, color = StudioColors.InkDim))
                    val items: List<Pair<AssistShape?, Int>> = listOf(
                        null to 0, AssistShape.LINE to 1, AssistShape.SQUARE to 2, AssistShape.RECT to 3, AssistShape.CIRCLE to 4, AssistShape.ELLIPSE to 5,
                    )
                    for ((s, icon) in items) {
                        ToolCell(width = 44.dp, height = 44.dp, selected = s == st.assistShape, onClick = {
                            st.assistShape = s
                            if (s != null) st.guide = null
                            onDismiss()
                        }) { Canvas(Modifier.size(28.dp)) { drawAssistIcon(icon, it) } }
                    }
                }
                Column(verticalArrangement = Arrangement.spacedBy(4.dp)) {
                    Text("RÉGUA", style = StudioType.Caption.copy(fontSize = 9.sp, color = StudioColors.InkDim))
                    RulerCell(RulerIcon.LINE, st.guide?.kind == GuideKind.LINE, onDismiss) {
                        st.assistShape = null; st.guideSnap = true; st.guide = place(GuideKind.LINE)
                    }
                    RulerCell(RulerIcon.ELLIPSE, st.guide?.kind == GuideKind.ELLIPSE, onDismiss) {
                        st.assistShape = null; st.guideSnap = true; st.guide = place(GuideKind.ELLIPSE)
                    }
                    RulerCell(RulerIcon.RECT, st.guide?.kind == GuideKind.RECT, onDismiss) {
                        st.assistShape = null; st.guideSnap = true; st.guide = place(GuideKind.RECT)
                    }
                    RulerCell(RulerIcon.MIRROR, st.mirrorGuide?.count == 2, onDismiss) { st.mirrorGuide = place(GuideKind.MIRROR, 2) }
                    RulerCell(RulerIcon.RADIAL, (st.mirrorGuide?.count ?: 2) > 2, onDismiss) { st.mirrorGuide = place(GuideKind.MIRROR, 6) }
                    RulerCell(RulerIcon.OFF, false, onDismiss) { st.assistShape = null; st.guide = null; st.mirrorGuide = null }
                }
            }
        }
    }
}

@Composable
private fun RulerCell(icon: RulerIcon, selected: Boolean, onDismiss: () -> Unit, onPick: () -> Unit) {
    ToolCell(width = 44.dp, height = 44.dp, selected = selected, onClick = { onPick(); onDismiss() }) {
        Canvas(Modifier.size(24.dp)) { drawRulerIcon(icon, it) }
    }
}

private val MirrorColor = Color(0xFFFFB020)

/** Desenha as réguas por cima da folha e põe as pegas (mover, rodar/esticar, largura). Só ocupa espaço nas pegas. */
@Composable
internal fun RulerOverlay(st: EditorState) {
    val g = st.guide
    val m = st.mirrorGuide
    if (g == null && m == null) return
    Canvas(Modifier.fillMaxSize()) {
        if (g != null) drawGuide(st, g, StudioColors.Accent)
        if (m != null) drawGuide(st, m, MirrorColor)
    }
    if (g != null) GuideHandles(st, g, StudioColors.Accent) { st.guide = it }
    if (m != null) GuideHandles(st, m, MirrorColor) { st.mirrorGuide = it }
}

private fun DrawScope.drawGuide(st: EditorState, g: Guide, color: Color) {
    val v = st.view
    fun scr(x: Float, y: Float): Offset {
        val p = v.projectToScreen(Point(x, y))
        return Offset(p.x, p.y)
    }
    val cr = cos(g.rot)
    val sr = sin(g.rot)
    val dashed = PathEffect.dashPathEffect(floatArrayOf(10.dp.toPx(), 6.dp.toPx()))
    val far = 6000f
    when (g.kind) {
        GuideKind.LINE -> drawLine(color, scr(g.cx - cr * far, g.cy - sr * far), scr(g.cx + cr * far, g.cy + sr * far), strokeWidth = 2.dp.toPx())
        GuideKind.MIRROR -> {
            if (g.count <= 2) {
                drawLine(color, scr(g.cx - cr * far, g.cy - sr * far), scr(g.cx + cr * far, g.cy + sr * far), strokeWidth = 1.6f.dp.toPx(), pathEffect = dashed)
            } else {
                for (k in 0 until g.count) {
                    val a = g.rot + k * 2f * PI.toFloat() / g.count
                    drawLine(color, scr(g.cx, g.cy), scr(g.cx + cos(a) * far, g.cy + sin(a) * far), strokeWidth = 1.6f.dp.toPx(), pathEffect = dashed)
                }
            }
        }
        GuideKind.ELLIPSE -> {
            val path = androidx.compose.ui.graphics.Path()
            for (i in 0..96) {
                val t = i * 2f * PI.toFloat() / 96f
                val lx = cos(t) * g.a
                val ly = sin(t) * g.b
                val o = scr(g.cx + lx * cr - ly * sr, g.cy + lx * sr + ly * cr)
                if (i == 0) path.moveTo(o.x, o.y) else path.lineTo(o.x, o.y)
            }
            path.close()
            drawPath(path, color, style = Stroke(width = 2.dp.toPx()))
        }
        GuideKind.RECT -> {
            val path = androidx.compose.ui.graphics.Path()
            val corners = listOf(-1f to -1f, 1f to -1f, 1f to 1f, -1f to 1f)
            corners.forEachIndexed { i, (sx, sy) ->
                val lx = sx * g.a
                val ly = sy * g.b
                val o = scr(g.cx + lx * cr - ly * sr, g.cy + lx * sr + ly * cr)
                if (i == 0) path.moveTo(o.x, o.y) else path.lineTo(o.x, o.y)
            }
            path.close()
            drawPath(path, color, style = Stroke(width = 2.dp.toPx()))
        }
    }
}

@Composable
private fun GuideHandles(st: EditorState, g: Guide, color: Color, onChange: (Guide) -> Unit) {
    val v = st.view
    val cr = cos(g.rot)
    val sr = sin(g.rot)
    val center = v.projectToScreen(Point(g.cx, g.cy))
    val endA = v.projectToScreen(Point(g.cx + cr * g.a, g.cy + sr * g.a))
    val sideB = v.projectToScreen(Point(g.cx - sr * g.b, g.cy + cr * g.b))
    val hasSide = g.kind == GuideKind.ELLIPSE || g.kind == GuideKind.RECT
    // Pega do meio: arrastar move a régua inteira.
    Handle(center, color, big = true) { drag ->
        val p = st.view.screenToProject(Point(center.x + drag.x, center.y + drag.y))
        onChange(g.copy(cx = p.x, cy = p.y))
    }
    // Pega da ponta: arrastar roda e estica (distância ao centro = meia-dimensão).
    Handle(endA, color, big = false) { drag ->
        val p = st.view.screenToProject(Point(endA.x + drag.x, endA.y + drag.y))
        val dx = p.x - g.cx
        val dy = p.y - g.cy
        onChange(g.copy(a = max(12f, hypot(dx, dy)), rot = atan2(dy, dx)))
    }
    if (hasSide) {
        Handle(sideB, color, big = false) { drag ->
            val p = st.view.screenToProject(Point(sideB.x + drag.x, sideB.y + drag.y))
            val dx = p.x - g.cx
            val dy = p.y - g.cy
            onChange(g.copy(b = max(12f, abs(-sr * dx + cr * dy))))
        }
    }
}

@Composable
private fun Handle(at: Point, color: Color, big: Boolean, onDrag: (Offset) -> Unit) {
    val d = if (big) 44.dp else 36.dp
    val px = with(LocalDensity.current) { d.toPx() }
    val latest = androidx.compose.runtime.rememberUpdatedState(onDrag)
    Box(
        Modifier.offset { IntOffset((at.x - px / 2f).roundToInt(), (at.y - px / 2f).roundToInt()) }.size(d)
            .pointerInput(Unit) {
                detectDragGestures { change, amount ->
                    change.consume()
                    latest.value(amount)
                }
            },
        contentAlignment = Alignment.Center,
    ) {
        Box(
            Modifier.size(if (big) 18.dp else 14.dp).clip(CircleShape).drawBehind { drawCircle(Color.White) }
                .border(2.dp, color, CircleShape)
        )
    }
}
