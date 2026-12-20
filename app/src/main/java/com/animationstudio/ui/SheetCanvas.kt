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
import androidx.compose.ui.graphics.Matrix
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

/** Folha, cenário, camadas, seleção e enquadramento da câmara, desenhados por cima do espaço de trabalho do editor. */
@Composable
internal fun SheetCanvas(
    st: EditorState,
    sel: SelectionState,
    mesh: MeshSession,
    rig: RigSession,
    sw: Float,
    sh: Float,
    camera: CameraTrack,
    camKey: CameraKey,
    camPath: FloatArray,
    selPath: Path,
    cameraMode: Boolean,
    previewMatrix: Matrix?,
) {
    // Folha branca sobre o espaço de trabalho escuro.
    Canvas(Modifier.fillMaxSize()) {
        val v = st.view
        withTransform({ edApplyView(v) }) {
            drawRect(Color.White, topLeft = Offset.Zero, size = Size(sw, sh))
            drawRect(Color.Black, topLeft = Offset.Zero, size = Size(sw, sh), style = Stroke(width = 1f / v.scale))
        }
    }
    // Cenário, onion skin, camadas de desenho, seleção flutuante, grelha e enquadramento da câmara.
    Canvas(Modifier.fillMaxSize().graphicsLayer { compositingStrategy = CompositingStrategy.Offscreen }) {
        val v = st.view
        val proj = st.project
        val fid = proj.currentFrameId
        val live = if (!st.gpuLiveOn && st.isInkTool && st.activePoints.isNotEmpty()) st.makeStroke(st.activePoints.toList()) else null
        val fl = st.floating
        val qd = st.quad
        val dash = PathEffect.dashPathEffect(floatArrayOf(10f / v.scale, 6f / v.scale))
        val drawWorld: DrawScope.() -> Unit = {
            drawFrameLayers(proj, fid, sw, sh, LayerKind.SCENERY, null, true, live, st.activeLayerId)
            if (st.onionOn && !st.playing && previewMatrix == null) {
                val cur = proj.currentFrame
                for (k in st.onionBefore downTo 1) {
                    val i = cur - k
                    if (i >= 0) drawOnionFrame(proj, proj.frameIds[i], sw, sh, StudioColors.Rose, 0.34f / k)
                }
                for (k in st.onionAfter downTo 1) {
                    val i = cur + k
                    if (i < proj.frameCount) drawOnionFrame(proj, proj.frameIds[i], sw, sh, StudioColors.Mint, 0.34f / k)
                }
            }
            drawFrameLayers(proj, fid, sw, sh, LayerKind.DRAWING, null, true, live, st.activeLayerId)
        }
        withTransform({ edApplyView(v) }) {
            clipRect(0f, 0f, sw, sh) {
                if (previewMatrix != null) {
                    withTransform({ transform(previewMatrix) }) { drawWorld() }
                } else {
                    drawWorld()
                    if (fl != null) {
                        if (qd != null) drawWarped(fl, qd) else drawImageData(fl, null, true)
                    }
                    drawGridOverlay(st.gridType, st.gridCell, sw, sh, Color(0xFF3DA5FF).copy(alpha = 0.55f), 1f / v.scale)
                }
            }
            if (cameraMode && previewMatrix == null && camPath.size >= 4) {
                val line = Path()
                line.moveTo(camPath[0], camPath[1])
                var pi = 2
                while (pi + 1 < camPath.size) { line.lineTo(camPath[pi], camPath[pi + 1]); pi += 2 }
                drawPath(line, StudioColors.Amber.copy(alpha = 0.85f), style = Stroke(width = 2f / v.scale, pathEffect = dash))
            }
            if (cameraMode && previewMatrix == null) {
                for ((kid, k) in camera.keys) {
                    val here = kid == st.project.currentFrameId
                    val r = (if (here) 7f else 5f) / v.scale
                    drawCircle(if (here) StudioColors.Amber else Color.White, r, Offset(k.cx, k.cy))
                    drawCircle(StudioColors.Amber, r, Offset(k.cx, k.cy), style = Stroke(width = 2f / v.scale))
                }
                val rect = camKey.rect(sw, sh)
                if (rect.size == 4) {
                    val dim = Path()
                    dim.fillType = PathFillType.EvenOdd
                    dim.addRect(Rect(-sw * 3f, -sh * 3f, sw * 4f, sh * 4f))
                    dim.moveTo(rect[0].x, rect[0].y)
                    for (i in 1..3) dim.lineTo(rect[i].x, rect[i].y)
                    dim.close()
                    drawPath(dim, Color.Black.copy(alpha = 0.4f))
                    val outline = Path()
                    outline.moveTo(rect[0].x, rect[0].y)
                    for (i in 1..3) outline.lineTo(rect[i].x, rect[i].y)
                    outline.close()
                    drawPath(outline, StudioColors.Amber, style = Stroke(width = 2.5f / v.scale))
                    val hr = 7f / v.scale
                    val cx = (rect[0].x + rect[2].x) / 2f
                    val cy = (rect[0].y + rect[2].y) / 2f
                    for (c in rect) {
                        drawCircle(Color.White, hr, Offset(c.x, c.y))
                        drawCircle(StudioColors.Amber, hr, Offset(c.x, c.y), style = Stroke(width = 2f / v.scale))
                        // Alça de rodar: seta curva fora do canto, na direção do centro para o canto.
                        val dx = c.x - cx
                        val dy = c.y - cy
                        val len = hypot(dx, dy).coerceAtLeast(1e-3f)
                        val off = 34.dp.toPx() / v.scale
                        val hx = c.x + dx / len * off
                        val hy = c.y + dy / len * off
                        val ar = 8f / v.scale
                        val start = Math.toDegrees(Math.atan2(dy.toDouble(), dx.toDouble())).toFloat() + 135f
                        drawCircle(Color.Black.copy(alpha = 0.45f), ar + 3f / v.scale, Offset(hx, hy))
                        drawArc(
                            Color.White, start, 250f, false, Offset(hx - ar, hy - ar), androidx.compose.ui.geometry.Size(ar * 2f, ar * 2f),
                            style = Stroke(width = 2.2f / v.scale, cap = StrokeCap.Round),
                        )
                    }
                    val arm = 10f / v.scale
                    drawLine(StudioColors.Amber, Offset(cx - arm, cy), Offset(cx + arm, cy), strokeWidth = 2f / v.scale)
                    drawLine(StudioColors.Amber, Offset(cx, cy - arm), Offset(cx, cy + arm), strokeWidth = 2f / v.scale)
                }
            }
            if (previewMatrix == null && fl != null && qd != null) {
                // Perspetiva: 4 cantos, 4 pegas de aresta (esticar/comprimir), rotação e pivô.
                val outline = Path()
                outline.moveTo(qd[0].x, qd[0].y)
                for (i in 1..3) outline.lineTo(qd[i].x, qd[i].y)
                outline.close()
                drawPath(outline, StudioColors.Accent, style = Stroke(width = 2f / v.scale, pathEffect = dash))
                val hr = 7f / v.scale
                for (c in qd) {
                    drawCircle(Color.White, hr, Offset(c.x, c.y))
                    drawCircle(StudioColors.Accent, hr, Offset(c.x, c.y), style = Stroke(width = 2f / v.scale))
                }
                for (i in 0 until 4) {
                    val m = QuadTransform.edgeMid(qd, i)
                    val half = hr * 0.8f
                    drawRect(Color.White, Offset(m.x - half, m.y - half), Size(half * 2f, half * 2f))
                    drawRect(StudioColors.Accent, Offset(m.x - half, m.y - half), Size(half * 2f, half * 2f), style = Stroke(width = 2f / v.scale))
                }
                val rh = QuadTransform.rotateHandle(qd, 28f / v.scale)
                val tm = QuadTransform.edgeMid(qd, 0)
                drawLine(StudioColors.Accent, Offset(tm.x, tm.y), Offset(rh.x, rh.y), strokeWidth = 2f / v.scale)
                drawCircle(Color.White, hr, Offset(rh.x, rh.y))
                drawCircle(StudioColors.Accent, hr, Offset(rh.x, rh.y), style = Stroke(width = 2f / v.scale))
                val pv = st.pivot ?: QuadTransform.centroid(qd)
                val pr = hr * 1.3f
                drawLine(StudioColors.Accent, Offset(qd[0].x, qd[0].y), Offset(qd[2].x, qd[2].y), strokeWidth = 1f / v.scale, alpha = 0.45f)
                drawLine(StudioColors.Accent, Offset(qd[1].x, qd[1].y), Offset(qd[3].x, qd[3].y), strokeWidth = 1f / v.scale, alpha = 0.45f)
                drawCircle(Color.White, pr, Offset(pv.x, pv.y))
                drawCircle(StudioColors.Accent, pr, Offset(pv.x, pv.y), style = Stroke(width = 2f / v.scale))
                drawCircle(StudioColors.Accent, pr * 0.3f, Offset(pv.x, pv.y))
            } else if (previewMatrix == null && fl != null) {
                val cs = fl.corners()
                val outline = Path()
                outline.moveTo(cs[0].x, cs[0].y)
                for (i in 1..3) outline.lineTo(cs[i].x, cs[i].y)
                outline.close()
                drawPath(outline, StudioColors.Accent, style = Stroke(width = 2f / v.scale, pathEffect = dash))
                val hr = 7f / v.scale
                for (c in cs) {
                    drawCircle(Color.White, hr, Offset(c.x, c.y))
                    drawCircle(StudioColors.Accent, hr, Offset(c.x, c.y), style = Stroke(width = 2f / v.scale))
                }
                for (k in 0..3) {
                    // Meio de cada lado: esticar ou comprimir.
                    val ex = (cs[k].x + cs[(k + 1) % 4].x) / 2f
                    val ey = (cs[k].y + cs[(k + 1) % 4].y) / 2f
                    drawRoundRect(Color.White, Offset(ex - hr * 0.8f, ey - hr * 0.8f), androidx.compose.ui.geometry.Size(hr * 1.6f, hr * 1.6f), androidx.compose.ui.geometry.CornerRadius(hr * 0.3f))
                    drawRoundRect(StudioColors.Accent, Offset(ex - hr * 0.8f, ey - hr * 0.8f), androidx.compose.ui.geometry.Size(hr * 1.6f, hr * 1.6f), androidx.compose.ui.geometry.CornerRadius(hr * 0.3f), style = Stroke(width = 2f / v.scale))
                }
                val rh = edRotateHandle(fl, 28f / v.scale)
                val top = Offset((cs[0].x + cs[1].x) / 2f, (cs[0].y + cs[1].y) / 2f)
                drawLine(StudioColors.Accent, top, Offset(rh.x, rh.y), strokeWidth = 2f / v.scale)
                drawCircle(Color.White, hr, Offset(rh.x, rh.y))
                drawCircle(StudioColors.Accent, hr, Offset(rh.x, rh.y), style = Stroke(width = 2f / v.scale))
            }
            if (previewMatrix == null && mesh.active) drawMeshOverlay(mesh, v.scale)
            if (previewMatrix == null && rig.active) drawRigOverlay(rig, v.scale, RigArt.poseIndex(rig.layer, st.project), st.project.frameCount, RigArt.bindIndex(rig.layer, st.project))
            if (previewMatrix == null && sel.mask != null) {
                drawPath(selPath, Color.Black, style = Stroke(width = 2.5f / v.scale))
                drawPath(selPath, Color.White, style = Stroke(width = 1.2f / v.scale, pathEffect = dash))
            }
            if (st.tool == Tool.LASSO && st.activePoints.size > 1 && sel.mode != SelMode.WAND) {
                val pts = st.activePoints.toList()
                val path = Path()
                if (sel.mode == SelMode.LASSO) {
                    path.moveTo(pts[0].x, pts[0].y)
                    for (i in 1 until pts.size) path.lineTo(pts[i].x, pts[i].y)
                    path.close()
                } else {
                    val a = pts.first()
                    val b = pts.last()
                    val r = Rect(minOf(a.x, b.x), minOf(a.y, b.y), maxOf(a.x, b.x), maxOf(a.y, b.y))
                    if (sel.mode == SelMode.ELLIPSE) path.addOval(r) else path.addRect(r)
                }
                drawPath(path, StudioColors.Accent, style = Stroke(width = 2f / v.scale, pathEffect = dash))
            }
        }
    }
}
