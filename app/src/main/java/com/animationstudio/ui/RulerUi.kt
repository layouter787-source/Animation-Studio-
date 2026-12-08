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
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.PathEffect
import androidx.compose.ui.graphics.StrokeJoin
import androidx.compose.ui.graphics.drawscope.rotate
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
import kotlin.math.ceil
import kotlin.math.floor
import kotlin.math.cos
import kotlin.math.hypot
import kotlin.math.max
import kotlin.math.min
import kotlin.math.roundToInt
import kotlin.math.sin

// Régua e ferramentas de apoio: um só botão. Toque = escolher (a régua aparece logo no meio do ecrã, pronta a usar);
// toque longo = desligar tudo. Com uma régua ligada aparecem o cadeado (o traço segue a régua ou fica livre) e as pegas
// para mover, rodar e esticar. A geometria (ponto mais próximo, espelho, formas) é do C++; aqui só interface.

private const val MIRROR_COUNTS = 5

private fun EditorState.rulerActive(): Boolean = assistShape != null || guide != null || mirrorGuide != null

/** Botão da régua (e, com régua ligada, o cadeado). Fica num canto da folha, do lado oposto ao das ferramentas. */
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
                val g = st.mirrorGuide ?: return@FloatingCell
                val order = intArrayOf(2, 3, 4, 6, 8)
                val i = order.indexOf(g.count).let { if (it < 0) 0 else (it + 1) % MIRROR_COUNTS }
                st.mirrorGuide = g.copy(count = order[i])
            }) { Text("${st.mirrorGuide?.count ?: 2}×", style = StudioType.Label.copy(fontSize = 11.sp, color = it), maxLines = 1) }
        }
        androidx.compose.foundation.layout.Box {
            ToolCellLong(selected = st.rulerActive(), onClick = onOpen, onLongClick = {
                st.assistShape = null; st.guide = null; st.mirrorGuide = null
            }) { Canvas(Modifier.size(20.dp)) { drawRulerIcon(RulerIcon.RULER, it) } }
        }
    }
}

@Composable
private fun ToolCellLong(selected: Boolean, onClick: () -> Unit, onLongClick: () -> Unit, content: @Composable (Color) -> Unit) {
    Box(Modifier.studioGlow(12.dp).padding(3.dp)) { ToolCell(selected = selected, onClick = onClick, onLongClick = onLongClick, content = content) }
}

private enum class RulerIcon { RULER, LINE, ELLIPSE, RECT, MIRROR, RADIAL, OFF, FREE, SQUARE, CIRCLE }

/** Ícones do botão de régua: traço fino arredondado, preenchimento suave e pontos nos nós; todos com o mesmo peso. */
private fun DrawScope.drawRulerIcon(k: RulerIcon, c: Color) {
    val w = size.width
    val sw = w * 0.08f
    val line = Stroke(width = sw, cap = StrokeCap.Round, join = StrokeJoin.Round)
    val soft = c.copy(alpha = 0.22f)
    fun dot(x: Float, y: Float, r: Float = w * 0.06f) = drawCircle(c, r, Offset(x * w, y * w))
    when (k) {
        RulerIcon.RULER -> rotate(-45f, Offset(w / 2f, w / 2f)) {
            val tl = Offset(w * 0.06f, w * 0.34f)
            val sz = Size(w * 0.88f, w * 0.32f)
            drawRoundRect(soft, tl, sz, CornerRadius(w * 0.08f))
            drawRoundRect(c, tl, sz, CornerRadius(w * 0.08f), style = line)
            for (i in 1..6) {
                val x = w * (0.06f + 0.88f * i / 7f)
                val h = if (i % 2 == 1) w * 0.14f else w * 0.08f
                drawLine(c, Offset(x, w * 0.34f), Offset(x, w * 0.34f + h), strokeWidth = sw * 0.75f, cap = StrokeCap.Round)
            }
        }
        RulerIcon.LINE -> {
            drawLine(c, Offset(w * 0.2f, w * 0.8f), Offset(w * 0.8f, w * 0.2f), strokeWidth = sw, cap = StrokeCap.Round)
            dot(0.2f, 0.8f); dot(0.8f, 0.2f)
        }
        RulerIcon.ELLIPSE -> {
            drawOval(soft, Offset(w * 0.1f, w * 0.26f), Size(w * 0.8f, w * 0.48f))
            drawOval(c, Offset(w * 0.1f, w * 0.26f), Size(w * 0.8f, w * 0.48f), style = line)
            dot(0.5f, 0.5f, w * 0.04f)
        }
        RulerIcon.CIRCLE -> {
            drawCircle(soft, w * 0.36f, Offset(w / 2f, w / 2f))
            drawCircle(c, w * 0.36f, Offset(w / 2f, w / 2f), style = line)
            dot(0.5f, 0.5f, w * 0.04f)
        }
        RulerIcon.RECT -> {
            drawRoundRect(soft, Offset(w * 0.1f, w * 0.24f), Size(w * 0.8f, w * 0.52f), CornerRadius(w * 0.07f))
            drawRoundRect(c, Offset(w * 0.1f, w * 0.24f), Size(w * 0.8f, w * 0.52f), CornerRadius(w * 0.07f), style = line)
        }
        RulerIcon.SQUARE -> {
            drawRoundRect(soft, Offset(w * 0.2f, w * 0.2f), Size(w * 0.6f, w * 0.6f), CornerRadius(w * 0.07f))
            drawRoundRect(c, Offset(w * 0.2f, w * 0.2f), Size(w * 0.6f, w * 0.6f), CornerRadius(w * 0.07f), style = line)
        }
        RulerIcon.FREE -> {
            val p = Path()
            p.moveTo(w * 0.14f, w * 0.66f)
            p.cubicTo(w * 0.28f, w * 0.16f, w * 0.44f, w * 0.9f, w * 0.58f, w * 0.46f)
            p.cubicTo(w * 0.66f, w * 0.22f, w * 0.78f, w * 0.34f, w * 0.86f, w * 0.3f)
            drawPath(p, c, style = line)
        }
        RulerIcon.MIRROR -> {
            drawLine(
                c, Offset(w * 0.5f, w * 0.1f), Offset(w * 0.5f, w * 0.9f), strokeWidth = sw * 0.9f, cap = StrokeCap.Round,
                pathEffect = PathEffect.dashPathEffect(floatArrayOf(w * 0.1f, w * 0.09f)),
            )
            val l = Path(); l.moveTo(w * 0.4f, w * 0.3f); l.lineTo(w * 0.4f, w * 0.7f); l.lineTo(w * 0.13f, w * 0.5f); l.close()
            val r = Path(); r.moveTo(w * 0.6f, w * 0.3f); r.lineTo(w * 0.6f, w * 0.7f); r.lineTo(w * 0.87f, w * 0.5f); r.close()
            drawPath(l, c)
            drawPath(r, soft)
            drawPath(r, c, style = line)
        }
        RulerIcon.RADIAL -> {
            drawCircle(soft, w * 0.14f, Offset(w / 2f, w / 2f))
            for (i in 0 until 3) {
                val a = i * PI.toFloat() / 3f - PI.toFloat() / 2f
                val dx = cos(a) * w * 0.38f; val dy = sin(a) * w * 0.38f
                drawLine(c, Offset(w / 2f - dx, w / 2f - dy), Offset(w / 2f + dx, w / 2f + dy), strokeWidth = sw * 0.85f, cap = StrokeCap.Round)
            }
            dot(0.5f, 0.5f, w * 0.07f)
        }
        RulerIcon.OFF -> {
            drawCircle(c, w * 0.34f, Offset(w / 2f, w / 2f), style = line)
            drawLine(c, Offset(w * 0.28f, w * 0.72f), Offset(w * 0.72f, w * 0.28f), strokeWidth = sw, cap = StrokeCap.Round)
        }
    }
}

private fun DrawScope.drawLockIcon(c: Color, locked: Boolean) {
    val w = size.width
    val sw = w * 0.09f
    val body = androidx.compose.ui.geometry.Size(w * 0.5f, w * 0.38f)
    drawRoundRect(c, Offset(w * 0.25f, w * 0.46f), body, androidx.compose.ui.geometry.CornerRadius(w * 0.06f), style = androidx.compose.ui.graphics.drawscope.Fill)
    val left = w * 0.33f
    val right = w * 0.67f
    val top = w * 0.14f
    drawLine(c, Offset(left, w * 0.46f), Offset(left, top + w * 0.12f), strokeWidth = sw, cap = StrokeCap.Round)
    drawArc(c, 180f, 180f, false, Offset(left, top), androidx.compose.ui.geometry.Size(right - left, w * 0.24f), style = Stroke(width = sw, cap = StrokeCap.Round))
    // Aberto: a haste direita sobe e fica solta.
    if (locked) drawLine(c, Offset(right, w * 0.46f), Offset(right, top + w * 0.12f), strokeWidth = sw, cap = StrokeCap.Round)
}

/** Escolha: à esquerda as ferramentas de apoio (formas), à direita as réguas. Escolher fecha e liga logo. */
@Composable
internal fun RulerPicker(st: EditorState, canvas: IntSize, onDismiss: () -> Unit) {
    val shape = RoundedCornerShape(16.dp)
    fun center(): Point = st.view.screenToProject(Point(canvas.width / 2f, canvas.height / 2f))
    fun half(): Float = max(40f, min(canvas.width, canvas.height) * 0.28f / st.view.scale)
    fun place(kind: GuideKind, count: Int = 2, bRatio: Float = 0.6f): Guide {
        val c = center(); val a = half()
        return Guide(kind, c.x, c.y, a, a * bRatio, 0f, count)
    }
    @Composable
    fun cell(icon: RulerIcon, label: String, sel: Boolean, onClick: () -> Unit) {
        ToolCell(width = 112.dp, height = 40.dp, selected = sel, onClick = { onClick(); onDismiss() }) { tint ->
            Row(Modifier.padding(horizontal = 10.dp), verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                Canvas(Modifier.size(22.dp)) { drawRulerIcon(icon, tint) }
                Text(label, style = StudioType.Label.copy(fontSize = 11.sp, color = tint), maxLines = 1)
            }
        }
    }
    Dialog(onDismissRequest = onDismiss, properties = DialogProperties(usePlatformDefaultWidth = false)) {
        Surface(color = StudioColors.Surface.copy(alpha = 0.95f), shape = shape, modifier = Modifier.border(1.dp, StudioColors.Outline, shape)) {
            Row(Modifier.padding(10.dp), horizontalArrangement = Arrangement.spacedBy(12.dp)) {
                Column(verticalArrangement = Arrangement.spacedBy(5.dp)) {
                    Text("APOIO", style = StudioType.Caption.copy(fontSize = 9.sp, color = StudioColors.InkDim), modifier = Modifier.padding(start = 4.dp))
                    val items = listOf(
                        Triple<AssistShape?, RulerIcon, String>(null, RulerIcon.FREE, "Livre"),
                        Triple(AssistShape.LINE, RulerIcon.LINE, "Linha"),
                        Triple(AssistShape.SQUARE, RulerIcon.SQUARE, "Quadrado"),
                        Triple(AssistShape.RECT, RulerIcon.RECT, "Retângulo"),
                        Triple(AssistShape.CIRCLE, RulerIcon.CIRCLE, "Círculo"),
                        Triple(AssistShape.ELLIPSE, RulerIcon.ELLIPSE, "Elipse"),
                    )
                    for ((s, icon, label) in items) {
                        cell(icon, label, s == st.assistShape) {
                            st.assistShape = s
                            if (s != null) st.guide = null
                        }
                    }
                }
                Column(verticalArrangement = Arrangement.spacedBy(5.dp)) {
                    Text("RÉGUA", style = StudioType.Caption.copy(fontSize = 9.sp, color = StudioColors.InkDim), modifier = Modifier.padding(start = 4.dp))
                    cell(RulerIcon.LINE, "Reta", st.guide?.kind == GuideKind.LINE) { st.assistShape = null; st.guideSnap = true; st.guide = place(GuideKind.LINE) }
                    cell(RulerIcon.ELLIPSE, "Elipse", st.guide?.kind == GuideKind.ELLIPSE) { st.assistShape = null; st.guideSnap = true; st.guide = place(GuideKind.ELLIPSE) }
                    cell(RulerIcon.RECT, "Retângulo", st.guide?.kind == GuideKind.RECT) { st.assistShape = null; st.guideSnap = true; st.guide = place(GuideKind.RECT) }
                    cell(RulerIcon.MIRROR, "Simetria", st.mirrorGuide?.count == 2) { st.mirrorGuide = place(GuideKind.MIRROR, 2) }
                    cell(RulerIcon.RADIAL, "Radial", (st.mirrorGuide?.count ?: 2) > 2) { st.mirrorGuide = place(GuideKind.MIRROR, 6) }
                    cell(RulerIcon.OFF, "Desligar", false) { st.assistShape = null; st.guide = null; st.mirrorGuide = null }
                }
            }
        }
    }
}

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

private val MirrorColor = Color(0xFFFFB020)

/** Traço com brilho suave por baixo: as réguas leem-se sobre o branco da folha e sobre o desenho. */
private fun DrawScope.glowLine(color: Color, a: Offset, b: Offset, width: Float, dashed: Boolean = false) {
    val fx = if (dashed) PathEffect.dashPathEffect(floatArrayOf(10.dp.toPx(), 7.dp.toPx())) else null
    drawLine(color.copy(alpha = 0.16f), a, b, strokeWidth = width + 6.dp.toPx(), cap = StrokeCap.Round, pathEffect = fx)
    drawLine(color, a, b, strokeWidth = width, cap = StrokeCap.Round, pathEffect = fx)
}

/** Marcas de régua ao longo da reta: pequenas a cada passo, maiores a cada 5; o passo duplica quando o zoom aperta. */
private fun DrawScope.drawTicks(st: EditorState, g: Guide, color: Color) {
    val v = st.view
    val cr = cos(g.rot); val sr = sin(g.rot)
    val scale = max(v.scale, 1e-3f)
    var step = 10f
    while (step * scale < 12.dp.toPx()) step *= 2f
    val c = v.screenToProject(Point(size.width / 2f, size.height / 2f))
    val t0 = (c.x - g.cx) * cr + (c.y - g.cy) * sr
    val half = hypot(size.width, size.height) / scale / 2f
    val i0 = floor((t0 - half) / step).toInt()
    val i1 = ceil((t0 + half) / step).toInt()
    if (i1 - i0 > 500) return
    for (i in i0..i1) {
        val t = i * step
        val major = i % 5 == 0
        val len = (if (major) 10.dp else 5.dp).toPx()
        val p = v.projectToScreen(Point(g.cx + cr * t, g.cy + sr * t))
        val q = v.projectToScreen(Point(g.cx + cr * t - sr, g.cy + sr * t + cr))
        var nx = q.x - p.x; var ny = q.y - p.y
        val l = hypot(nx, ny)
        if (l < 1e-4f) continue
        nx /= l; ny /= l
        drawLine(color.copy(alpha = if (major) 0.95f else 0.55f), Offset(p.x, p.y), Offset(p.x + nx * len, p.y + ny * len), strokeWidth = 1.2f.dp.toPx(), cap = StrokeCap.Round)
    }
}

private fun DrawScope.drawGuide(st: EditorState, g: Guide, color: Color) {
    val v = st.view
    fun scr(x: Float, y: Float): Offset { val p = v.projectToScreen(Point(x, y)); return Offset(p.x, p.y) }
    val cr = cos(g.rot); val sr = sin(g.rot)
    val lw = 2.dp.toPx()
    when (g.kind) {
        GuideKind.LINE -> {
            val L = 6000f
            val a = scr(g.cx - cr * L, g.cy - sr * L)
            val b = scr(g.cx + cr * L, g.cy + sr * L)
            drawLine(color.copy(alpha = 0.09f), a, b, strokeWidth = 30.dp.toPx())  // corpo da régua
            glowLine(color, a, b, lw)
            drawTicks(st, g, color)
        }
        GuideKind.MIRROR -> {
            val L = 6000f
            if (g.count <= 2) {
                glowLine(color, scr(g.cx - cr * L, g.cy - sr * L), scr(g.cx + cr * L, g.cy + sr * L), 1.6f.dp.toPx(), dashed = true)
            } else {
                for (k in 0 until g.count) {
                    val a = g.rot + k * 2f * PI.toFloat() / g.count
                    glowLine(color, scr(g.cx, g.cy), scr(g.cx + cos(a) * L, g.cy + sin(a) * L), 1.6f.dp.toPx(), dashed = true)
                }
                val c = scr(g.cx, g.cy)
                drawCircle(color.copy(alpha = 0.18f), 11.dp.toPx(), c)
                drawCircle(color, 11.dp.toPx(), c, style = Stroke(width = 1.6f.dp.toPx()))
            }
        }
        GuideKind.ELLIPSE -> {
            val path = Path()
            for (i in 0..96) {
                val t = i * 2f * PI.toFloat() / 96f
                val lx = cos(t) * g.a; val ly = sin(t) * g.b
                val o = scr(g.cx + lx * cr - ly * sr, g.cy + lx * sr + ly * cr)
                if (i == 0) path.moveTo(o.x, o.y) else path.lineTo(o.x, o.y)
            }
            path.close()
            drawPath(path, color.copy(alpha = 0.07f))
            drawPath(path, color.copy(alpha = 0.16f), style = Stroke(width = lw + 6.dp.toPx(), join = StrokeJoin.Round))
            drawPath(path, color, style = Stroke(width = lw, join = StrokeJoin.Round))
            centerCross(scr(g.cx, g.cy), color)
        }
        GuideKind.RECT -> {
            val path = Path()
            val cs = listOf(-1f to -1f, 1f to -1f, 1f to 1f, -1f to 1f)
            cs.forEachIndexed { i, (sx, sy) ->
                val lx = sx * g.a; val ly = sy * g.b
                val o = scr(g.cx + lx * cr - ly * sr, g.cy + lx * sr + ly * cr)
                if (i == 0) path.moveTo(o.x, o.y) else path.lineTo(o.x, o.y)
            }
            path.close()
            drawPath(path, color.copy(alpha = 0.07f))
            drawPath(path, color.copy(alpha = 0.16f), style = Stroke(width = lw + 6.dp.toPx(), join = StrokeJoin.Round))
            drawPath(path, color, style = Stroke(width = lw, join = StrokeJoin.Round))
            centerCross(scr(g.cx, g.cy), color)
        }
    }
}

private fun DrawScope.centerCross(c: Offset, color: Color) {
    val arm = 6.dp.toPx()
    drawLine(color.copy(alpha = 0.8f), Offset(c.x - arm, c.y), Offset(c.x + arm, c.y), strokeWidth = 1.4f.dp.toPx(), cap = StrokeCap.Round)
    drawLine(color.copy(alpha = 0.8f), Offset(c.x, c.y - arm), Offset(c.x, c.y + arm), strokeWidth = 1.4f.dp.toPx(), cap = StrokeCap.Round)
}

@Composable
private fun GuideHandles(st: EditorState, g: Guide, color: Color, onChange: (Guide) -> Unit) {
    val v = st.view
    val cr = cos(g.rot); val sr = sin(g.rot)
    fun scr(x: Float, y: Float): Point = v.projectToScreen(Point(x, y))
    val center = scr(g.cx, g.cy)
    val endA = scr(g.cx + cr * g.a, g.cy + sr * g.a)
    val sideB = scr(g.cx - sr * g.b, g.cy + cr * g.b)
    val hasSide = g.kind == GuideKind.ELLIPSE || g.kind == GuideKind.RECT
    // Pega do meio: arrastar move a régua inteira.
    Handle(center, color, 0) { drag ->
        val p = st.view.screenToProject(Point(center.x + drag.x, center.y + drag.y))
        onChange(g.copy(cx = p.x, cy = p.y))
    }
    // Pega da ponta: arrastar roda e estica (distância ao centro = meia-dimensão).
    Handle(endA, color, 1) { drag ->
        val p = st.view.screenToProject(Point(endA.x + drag.x, endA.y + drag.y))
        val dx = p.x - g.cx; val dy = p.y - g.cy
        onChange(g.copy(a = max(12f, hypot(dx, dy)), rot = atan2(dy, dx)))
    }
    if (hasSide) {
        Handle(sideB, color, 2) { drag ->
            val p = st.view.screenToProject(Point(sideB.x + drag.x, sideB.y + drag.y))
            val dx = p.x - g.cx; val dy = p.y - g.cy
            onChange(g.copy(b = max(12f, abs(-sr * dx + cr * dy))))
        }
    }
}

/** Pega redonda com sombra e um sinal dentro: cruz = mover, arco = rodar/esticar, barras = largura. */
@Composable
private fun Handle(at: Point, color: Color, kind: Int, onDrag: (Offset) -> Unit) {
    val d = if (kind == 0) 48.dp else 40.dp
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
        Canvas(Modifier.size(if (kind == 0) 26.dp else 22.dp)) {
            val r = size.minDimension / 2f
            val c = Offset(r, r)
            drawCircle(Color.Black.copy(alpha = 0.28f), r, Offset(r, r + 1.5.dp.toPx()))
            drawCircle(Color.White, r, c)
            drawCircle(color, r, c, style = Stroke(width = 2.dp.toPx()))
            val a = r * 0.5f
            val sw = 1.8f.dp.toPx()
            when (kind) {
                0 -> {
                    drawLine(color, Offset(c.x - a, c.y), Offset(c.x + a, c.y), strokeWidth = sw, cap = StrokeCap.Round)
                    drawLine(color, Offset(c.x, c.y - a), Offset(c.x, c.y + a), strokeWidth = sw, cap = StrokeCap.Round)
                }
                1 -> drawArc(color, 40f, 270f, false, Offset(c.x - a, c.y - a), Size(a * 2f, a * 2f), style = Stroke(width = sw, cap = StrokeCap.Round))
                else -> {
                    drawLine(color, Offset(c.x - a, c.y - a * 0.4f), Offset(c.x + a, c.y - a * 0.4f), strokeWidth = sw, cap = StrokeCap.Round)
                    drawLine(color, Offset(c.x - a, c.y + a * 0.4f), Offset(c.x + a, c.y + a * 0.4f), strokeWidth = sw, cap = StrokeCap.Round)
                }
            }
        }
    }
}
