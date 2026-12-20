package com.animationstudio.ui

import android.content.Context
import android.graphics.BitmapFactory
import android.net.Uri
import android.os.SystemClock
import android.widget.Toast
import androidx.activity.compose.BackHandler
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.animation.AnimatedVisibility
import androidx.compose.animation.core.tween
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.slideInHorizontally
import androidx.compose.animation.slideOutHorizontally
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.gestures.calculateCentroid
import androidx.compose.foundation.gestures.calculatePan
import androidx.compose.foundation.gestures.calculateRotation
import androidx.compose.foundation.gestures.calculateZoom
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.FitScreen
import androidx.compose.material3.Icon
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.clipToBounds
import androidx.compose.ui.draw.rotate
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.geometry.Rect
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.geometry.isSpecified
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.CompositingStrategy
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.PathEffect
import androidx.compose.ui.graphics.PathFillType
import androidx.compose.ui.graphics.asAndroidBitmap
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.DrawTransform
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.drawscope.clipRect
import androidx.compose.ui.graphics.drawscope.withTransform
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.input.pointer.PointerInputChange
import androidx.compose.ui.input.pointer.PointerType
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.input.pointer.positionChanged
import androidx.compose.ui.layout.onGloballyPositioned
import androidx.compose.ui.layout.onSizeChanged
import androidx.compose.ui.layout.positionInRoot
import androidx.compose.ui.platform.LocalConfiguration
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.IntSize
import androidx.compose.ui.unit.dp
import com.animationstudio.data.NativeGesture
import com.animationstudio.data.ProjectMeta
import com.animationstudio.data.ProjectStore
import com.animationstudio.data.ProjectType
import com.animationstudio.domain.Affine
import com.animationstudio.domain.BrushLibrary
import com.animationstudio.domain.BrushStroke
import com.animationstudio.domain.CameraKey
import com.animationstudio.domain.read
import com.animationstudio.domain.with
import com.animationstudio.domain.CameraMath
import com.animationstudio.domain.CameraTrack
import com.animationstudio.domain.ImageData
import com.animationstudio.domain.Lasso
import com.animationstudio.domain.NativeRig
import com.animationstudio.domain.LayerKind
import com.animationstudio.domain.PlayMode
import com.animationstudio.domain.Point
import com.animationstudio.domain.Project
import com.animationstudio.domain.QuadTransform
import com.animationstudio.domain.SelOp
import com.animationstudio.domain.StrokeStabilizer
import com.animationstudio.domain.ViewTransform
import com.animationstudio.domain.addFill
import com.animationstudio.domain.frameClip
import com.animationstudio.domain.importImages
import com.animationstudio.domain.insertFrameAt
import com.animationstudio.domain.moveLayer
import com.animationstudio.domain.nextPlaybackStep
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import kotlinx.coroutines.withTimeoutOrNull
import kotlin.math.atan2
import kotlin.math.hypot
import kotlin.math.roundToInt

/** Camada de toque do editor: 1 dedo/caneta usa a ferramenta, 2 dedos navegam, 2/3 toques rápidos desfazem/refazem (motor C++). */
@Composable
internal fun EditorTouchLayer(
    st: EditorState,
    sel: SelectionState,
    mesh: MeshSession,
    rig: RigSession,
    rigUi: RigUi,
    multiTouch: MultiTouch,
    sw: Float,
    sh: Float,
    camera: () -> CameraTrack,
    cameraMode: () -> Boolean,
    camRec: () -> Boolean,
    editCamera: (Float, Float, Float, Float) -> Unit,
    requestFill: (Point) -> Unit,
    requestSelect: (List<Point>) -> Unit,
    requestLiftMarquee: () -> Unit,
    toast: (String) -> Unit,
) {
    // Entrada: 1 dedo/caneta usa a ferramenta; 2 dedos navegam (ou transformam a seleção flutuante).
    Box(
        Modifier.fillMaxSize().pointerInput(Unit) {
            awaitEachGesture {
                val down = awaitFirstDown(requireUnconsumed = false)
                if (rig.active && !cameraMode() && !st.playing) {
                    rigGesture(down, rig, st, rigUi) { toast(it) }
                    return@awaitEachGesture
                }
                if (mesh.active && !cameraMode() && !st.playing) {
                    meshGesture(down, mesh, st)
                    return@awaitEachGesture
                }
                if (st.playing && !(camRec() && cameraMode())) {
                    do { val e = awaitPointerEvent() } while (e.changes.any { it.pressed })
                    return@awaitEachGesture
                }
                // Modo câmara: um dedo move o enquadramento; dois dedos ampliam e rodam. Cada gesto cria/atualiza o keyframe.
                if (cameraMode()) {
                    var last = down.position
                    down.consume()
                    // Alças do enquadramento (como no Rough Animator): cantos esticam (escala), setas fora dos cantos rodam; o resto move.
                    var handle = 0  // 1 = escala, 2 = rodar
                    var pivot = Offset.Zero
                    val ck = CameraMath.at(st.project.frameIds, camera(), st.project.currentFrame.toFloat(), sw, sh)
                    val rc = ck.rect(sw, sh)
                    if (rc.size == 4) {
                        val sc = rc.map { st.view.projectToScreen(it) }
                        val mid = Offset((sc[0].x + sc[2].x) / 2f, (sc[0].y + sc[2].y) / 2f)
                        pivot = mid
                        val rHit = 26.dp.toPx()
                        for (c in sc) {
                            if (hypot(down.position.x - c.x, down.position.y - c.y) <= rHit) handle = 1
                            val dx = c.x - mid.x
                            val dy = c.y - mid.y
                            val len = hypot(dx, dy).coerceAtLeast(1e-3f)
                            val hx = c.x + dx / len * 34.dp.toPx()
                            val hy = c.y + dy / len * 34.dp.toPx()
                            if (handle == 0 && hypot(down.position.x - hx, down.position.y - hy) <= rHit) handle = 2
                        }
                    }
                    do {
                        val event = awaitPointerEvent()
                        val pressed = event.changes.count { it.pressed }
                        if (handle != 0 && pressed == 1) {
                            val ch = event.changes.firstOrNull { it.pressed }
                            if (ch != null) {
                                val dPrev = hypot(last.x - pivot.x, last.y - pivot.y).coerceAtLeast(1f)
                                val dCur = hypot(ch.position.x - pivot.x, ch.position.y - pivot.y).coerceAtLeast(1f)
                                if (handle == 1) {
                                    editCamera(0f, 0f, dCur / dPrev, 0f)
                                } else {
                                    val a0 = Math.atan2((last.y - pivot.y).toDouble(), (last.x - pivot.x).toDouble())
                                    val a1 = Math.atan2((ch.position.y - pivot.y).toDouble(), (ch.position.x - pivot.x).toDouble())
                                    var da = (a1 - a0).toFloat()
                                    if (da > Math.PI.toFloat()) da -= 2f * Math.PI.toFloat()
                                    if (da < -Math.PI.toFloat()) da += 2f * Math.PI.toFloat()
                                    editCamera(0f, 0f, 1f, da)
                                }
                                last = ch.position
                            }
                        } else if (pressed >= 2) {
                            val c = event.calculateCentroid(useCurrent = true)
                            if (c.isSpecified) {
                                val pan = event.calculatePan()
                                val zoom = event.calculateZoom()
                                val rot = Math.toRadians(event.calculateRotation().toDouble()).toFloat()
                                val cur = st.view.screenToProject(Point(c.x, c.y))
                                val prev = st.view.screenToProject(Point(c.x - pan.x, c.y - pan.y))
                                editCamera(cur.x - prev.x, cur.y - prev.y, zoom, rot)
                            }
                            val first = event.changes.firstOrNull()
                            if (first != null) last = first.position
                        } else if (pressed == 1) {
                            val ch = event.changes.firstOrNull { it.pressed }
                            if (ch != null) {
                                val a = st.view.screenToProject(Point(last.x, last.y))
                                val b = st.view.screenToProject(Point(ch.position.x, ch.position.y))
                                editCamera(b.x - a.x, b.y - a.y, 1f, 0f)
                                last = ch.position
                            }
                        }
                        event.changes.forEach { if (it.positionChanged()) it.consume() }
                    } while (event.changes.any { it.pressed })
                    return@awaitEachGesture
                }
                val tool = st.tool
                val downIsPen = edIsPen(down)
                val navOnly = st.penOnly && !downIsPen
                val inkTool = st.isInkTool
                var floatMode = 0
                if (tool == Tool.LASSO && !navOnly) {
                    val f0 = st.floating
                    if (f0 != null) {
                        val q0 = st.quad
                        floatMode = if (q0 != null) {
                            QuadTransform.hit(q0, st.pivot ?: QuadTransform.centroid(q0), st.view, down.position.x, down.position.y, 26.dp.toPx())
                        } else {
                            edHitFloating(f0, st.view, down.position, 26.dp.toPx())
                        }
                        if (floatMode == 0) st.commitFloating()
                    }
                }
                // Seleção por máscara (só contorno): tocar dentro dela levanta-a, para depois a arrastar.
                if (tool == Tool.LASSO && !navOnly && st.floating == null && sel.mask != null && sel.op == SelOp.REPLACE &&
                    sel.contains(st.view.screenToProject(Point(down.position.x, down.position.y)))
                ) {
                    requestLiftMarquee()
                    down.consume()
                    do { val e = awaitPointerEvent() } while (e.changes.any { it.pressed })
                    return@awaitEachGesture
                }
                val lassoDraw = tool == Tool.LASSO && st.floating == null && !navOnly
                val stab = if (inkTool && !navOnly) StrokeStabilizer(st.stabilizer) else null
                var drawing = !navOnly && (inkTool || lassoDraw)
                var multi = false
                var moved = false
                var rejected = false
                val downPos = down.position
                var lastScreen = downPos
                var lastRawS = Point(downPos.x, downPos.y)
                // Pressão real do ponteiro (caneta). Os pontos intermédios do Compose não trazem pressão: interpolam-se entre as duas leituras reais vizinhas.
                var curP = down.pressure.coerceIn(0f, 1f)
                var lastP = curP
                val startProj = st.view.screenToProject(Point(downPos.x, downPos.y))

                // [tMs] = instante real do evento da caneta: o motor da AnimBrush usa-o como tempo entre amostras.
                fun pushPoint(p: Point, tMs: Long) {
                    val last = st.activePoints.lastOrNull()
                    if (last == null || hypot(p.x - last.x, p.y - last.y) >= 0.2f / st.view.scale) {
                        val q = p.copy(p = curP)
                        st.activePoints.add(q)
                        if (inkTool) st.liveMove(q, tMs)
                    }
                }

                st.activePoints.clear()
                if (drawing) {
                    val first = if (stab != null) stab.start(lastRawS, down.uptimeMillis) else lastRawS
                    val firstPoint = st.view.screenToProject(first).copy(p = curP)
                    st.activePoints.add(firstPoint)
                    if (inkTool) st.liveBegin(firstPoint, down.uptimeMillis, sw, sh)
                }
                down.consume()
                // Gestos de vários dedos (C++): aplica o que o motor decidiu.
                fun applyGesture(mask: Int) {
                    if (mask and NativeGesture.CANCEL_STROKE != 0 && drawing) { drawing = false; st.activePoints.clear(); st.liveCancel() }
                    if (mask and NativeGesture.UNDO != 0) st.undo()
                    if (mask and NativeGesture.REDO != 0) st.redo()
                }
                multiTouch.reset()
                applyGesture(multiTouch.down(down.id.value, down.position.x, down.position.y, down.uptimeMillis))
                var lastEvent: androidx.compose.ui.input.pointer.PointerEvent? = null
                do {
                    // Com 2+ dedos pousados que ainda podem ser um toque, acorda a cada 40 ms para a repetição de quem os mantém.
                    val waited = if (multiTouch.pending()) withTimeoutOrNull(40L) { awaitPointerEvent() } else awaitPointerEvent()
                    val event = waited ?: lastEvent ?: awaitPointerEvent()
                    if (waited != null) { applyGesture(multiTouch.feed(event.changes)); lastEvent = event } else applyGesture(multiTouch.tick())
                    val penDown = event.changes.any { it.pressed && edIsPen(it) }
                    // Rejeição de palma: se a caneta aparece, o toque que começou antes é ignorado.
                    if (st.palmReject && !downIsPen && penDown) {
                        if (drawing) { drawing = false; st.activePoints.clear(); st.liveCancel() }
                        rejected = true
                    }
                    if (rejected) {
                        event.changes.forEach { it.consume() }
                        continue
                    }
                    val changes = if (st.palmReject && downIsPen) event.changes.filter { edIsPen(it) } else event.changes
                    val pressedCount = changes.count { it.pressed }
                    if (pressedCount >= 2) {
                        multi = true
                        if (drawing) { drawing = false; st.activePoints.clear(); st.liveCancel() }
                    }
                    val navigating = (pressedCount >= 2 && !multiTouch.pending()) || (navOnly && pressedCount >= 1)
                    if (navigating) {
                        val c = event.calculateCentroid(useCurrent = true)
                        if (c.isSpecified) {
                            val pan = event.calculatePan()
                            val zoom = event.calculateZoom()
                            val rotRad = Math.toRadians(event.calculateRotation().toDouble()).toFloat()
                            val fl = st.floating
                            if (pressedCount >= 2 && tool == Tool.LASSO && fl != null) {
                                val cur = st.view.screenToProject(Point(c.x, c.y))
                                val prev = st.view.screenToProject(Point(c.x - pan.x, c.y - pan.y))
                                val aff = Affine.around(cur, zoom.coerceIn(0.5f, 2f), rotRad, cur.x - prev.x, cur.y - prev.y)
                                val q2 = st.quad
                                if (q2 != null) {
                                    st.quad = q2.map { aff.map(it) }
                                    val pv2 = st.pivot
                                    if (pv2 != null) st.pivot = aff.map(pv2)
                                } else {
                                    st.floating = fl.transformed(aff)
                                }
                            } else {
                                val focus = Point(c.x, c.y)
                                var v = st.view.panBy(pan.x, pan.y)
                                v = v.zoomAround(focus, zoom)
                                v = v.rotateAround(focus, rotRad)
                                st.view = v
                            }
                        }
                    } else if (pressedCount == 1) {
                        val ch = changes.firstOrNull { it.id == down.id }
                        if (ch != null && ch.pressed) {
                            if ((ch.position - downPos).getDistance() > 24f) moved = true
                            if (drawing && !multi) {
                                if (stab != null) {
                                    // Estabiliza em pixels de ecrã e só depois converte para a folha.
                                    val newP = ch.pressure.coerceIn(0f, 1f)
                                    val hist = ch.historical
                                    for ((hi, h) in hist.withIndex()) {
                                        curP = lastP + (newP - lastP) * (hi + 1) / (hist.size + 1)
                                        lastRawS = Point(h.position.x, h.position.y)
                                        pushPoint(st.view.screenToProject(stab.next(lastRawS, h.uptimeMillis)), h.uptimeMillis)
                                    }
                                    curP = newP
                                    lastRawS = Point(ch.position.x, ch.position.y)
                                    pushPoint(st.view.screenToProject(stab.next(lastRawS, ch.uptimeMillis)), ch.uptimeMillis)
                                    lastP = newP
                                } else {
                                    // Laço: sempre contorno livre desenhado com o dedo.
                                    pushPoint(st.view.screenToProject(Point(ch.position.x, ch.position.y)), ch.uptimeMillis)
                                }
                            } else if (floatMode != 0 && !multi) {
                                val fl = st.floating
                                val q = st.quad
                                val cur = st.view.screenToProject(Point(ch.position.x, ch.position.y))
                                val prev = st.view.screenToProject(Point(lastScreen.x, lastScreen.y))
                                if (fl != null && q != null) {
                                    // Perspetiva: canto livre, aresta estica/comprime, pivô, rotação em torno do pivô, corpo.
                                    val dx = cur.x - prev.x
                                    val dy = cur.y - prev.y
                                    val pv = st.pivot ?: QuadTransform.centroid(q)
                                    when {
                                        floatMode == QuadTransform.BODY -> {
                                            st.quad = QuadTransform.translate(q, dx, dy)
                                            val p0 = st.pivot
                                            if (p0 != null) st.pivot = Point(p0.x + dx, p0.y + dy)
                                        }
                                        floatMode in QuadTransform.CORNER0..(QuadTransform.CORNER0 + 3) -> {
                                            val i = floatMode - QuadTransform.CORNER0
                                            st.quad = q.mapIndexed { k, p -> if (k == i) Point(p.x + dx, p.y + dy) else p }
                                        }
                                        floatMode in QuadTransform.EDGE0..(QuadTransform.EDGE0 + 3) ->
                                            st.quad = QuadTransform.dragEdge(q, floatMode - QuadTransform.EDGE0, dx, dy)
                                        floatMode == QuadTransform.PIVOT -> st.pivot = Point(pv.x + dx, pv.y + dy)
                                        floatMode == QuadTransform.ROTATE -> {
                                            val a0 = atan2(prev.y - pv.y, prev.x - pv.x)
                                            val a1 = atan2(cur.y - pv.y, cur.x - pv.x)
                                            st.quad = QuadTransform.rotate(q, pv, a1 - a0)
                                        }
                                    }
                                } else if (fl != null) {
                                    val b = fl.bounds()
                                    val cc = Point(b.cx, b.cy)
                                    when (floatMode) {
                                        1 -> st.floating = fl.transformed(Affine.translate(cur.x - prev.x, cur.y - prev.y))
                                        2 -> {
                                            val d0 = hypot(prev.x - cc.x, prev.y - cc.y)
                                            val d1 = hypot(cur.x - cc.x, cur.y - cc.y)
                                            if (d0 > 0.001f) st.floating = fl.transformed(Affine.around(cc, (d1 / d0).coerceIn(0.5f, 2f), 0f, 0f, 0f))
                                        }
                                        3 -> {
                                            val a0 = atan2(prev.y - cc.y, prev.x - cc.x)
                                            val a1 = atan2(cur.y - cc.y, cur.x - cc.x)
                                            st.floating = fl.transformed(Affine.around(cc, 1f, a1 - a0, 0f, 0f))
                                        }
                                        in 4..7 -> {
                                            // Esticar/comprimir (squash and stretch): só ao longo do eixo do lado puxado; o lado oposto fica parado.
                                            val cs = fl.corners()
                                            val k = floatMode - 4
                                            val a = cs[k]
                                            val b = cs[(k + 1) % 4]
                                            val oa = cs[(k + 3) % 4]
                                            val ob = cs[(k + 2) % 4]
                                            val mx = (a.x + b.x) / 2f
                                            val my = (a.y + b.y) / 2f
                                            val ax = (oa.x + ob.x) / 2f
                                            val ay = (oa.y + ob.y) / 2f
                                            val len = hypot(mx - ax, my - ay)
                                            if (len > 0.001f) {
                                                val ux = (mx - ax) / len
                                                val uy = (my - ay) / len
                                                val d0 = (prev.x - ax) * ux + (prev.y - ay) * uy
                                                val d1 = (cur.x - ax) * ux + (cur.y - ay) * uy
                                                if (d0 > 0.001f) st.floating = fl.transformed(Affine.stretchAlong(Point(ax, ay), ux, uy, (d1 / d0).coerceIn(0.2f, 5f)))
                                            }
                                        }
                                    }
                                }
                            }
                            lastScreen = ch.position
                        }
                    }
                    event.changes.forEach { if (it.positionChanged()) it.consume() }
                } while (event.changes.any { it.pressed })

                if (drawing && stab != null) {
                    val endT = SystemClock.uptimeMillis()
                    for (p in stab.finish(lastRawS)) pushPoint(st.view.screenToProject(p), endT)
                    st.commitStroke()
                } else if (drawing && lassoDraw) {
                    val poly = st.activePoints.toList()
                    st.activePoints.clear()
                    if (sel.mode == SelMode.WAND) {
                        if (!moved) requestSelect(listOf(startProj))
                    } else if (poly.size >= (if (sel.mode == SelMode.LASSO) 3 else 2)) {
                        requestSelect(poly)
                    }
                } else if (tool == Tool.BUCKET && !multi && !moved && !rejected && !navOnly) {
                    requestFill(startProj)
                } else {
                    st.activePoints.clear()
                    st.liveCancel()
                }
            }
        }
    )
}
