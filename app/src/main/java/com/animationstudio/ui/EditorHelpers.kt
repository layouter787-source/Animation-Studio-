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

internal fun DrawTransform.edApplyView(v: ViewTransform) {
    translate(v.tx, v.ty)
    rotate(v.rotationDegrees, Offset.Zero)
    scale(v.scale, v.scale, Offset.Zero)
}

internal fun edIsPen(c: PointerInputChange): Boolean = c.type == PointerType.Stylus || c.type == PointerType.Eraser

/** Pega de rotação: acima do meio do lado de cima da imagem, a [dist] (unidades da folha). */
internal fun edRotateHandle(f: ImageData, dist: Float): Point {
    val c = f.corners()
    val top = Point((c[0].x + c[1].x) / 2f, (c[0].y + c[1].y) / 2f)
    val bottom = Point((c[3].x + c[2].x) / 2f, (c[3].y + c[2].y) / 2f)
    var ux = top.x - bottom.x
    var uy = top.y - bottom.y
    val l = hypot(ux, uy)
    if (l > 0f) { ux /= l; uy /= l }
    return Point(top.x + ux * dist, top.y + uy * dist)
}

/** 0 = fora, 1 = corpo (mover), 2 = canto (escalar), 3 = pega de rotação, 4..7 = meio de um lado (esticar/comprimir: cima, direita, baixo, esquerda). */
internal fun edHitFloating(f: ImageData, v: ViewTransform, pos: Offset, slop: Float): Int {
    val handle = v.projectToScreen(edRotateHandle(f, slop / v.scale))
    if (hypot(pos.x - handle.x, pos.y - handle.y) <= slop) return 3
    val corners = f.corners().map { v.projectToScreen(it) }
    for (c in corners) if (hypot(pos.x - c.x, pos.y - c.y) <= slop) return 2
    for (k in 0..3) {
        val a = corners[k]
        val b = corners[(k + 1) % 4]
        if (hypot(pos.x - (a.x + b.x) / 2f, pos.y - (a.y + b.y) / 2f) <= slop) return 4 + k
    }
    return if (Lasso.pointInPolygon(Point(pos.x, pos.y), corners)) 1 else 0
}
