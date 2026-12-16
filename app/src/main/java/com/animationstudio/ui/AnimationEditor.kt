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
import kotlin.math.atan2
import kotlin.math.hypot
import kotlin.math.roundToInt

private sealed interface EditorDialog {
    data object Menu : EditorDialog
    data class ColorPicker(val method: ColorMethod) : EditorDialog
    data object AddLayer : EditorDialog
    data class LayerOptions(val layerId: Long) : EditorDialog
    data class FrameActions(val index: Int) : EditorDialog
    data class BrushLibrary(val tool: Tool) : EditorDialog
    data class BrushSettings(val tool: Tool) : EditorDialog
    data object BucketSettings : EditorDialog
    data object FpsEdit : EditorDialog
    data object Onion : EditorDialog
    data object Grid : EditorDialog
    data object Resolution : EditorDialog
    data object Organize : EditorDialog
    data object Ruler : EditorDialog
}

/** Painel de ferramenta aberto no lugar da barra de ferramentas (a barra fecha e o painel abre). */
private enum class SidePanel { LASSO }

private fun DrawTransform.applyView(v: ViewTransform) {
    translate(v.tx, v.ty)
    rotate(v.rotationDegrees, Offset.Zero)
    scale(v.scale, v.scale, Offset.Zero)
}

private fun Offset.toPoint() = Point(x, y)

private fun isPen(c: PointerInputChange): Boolean = c.type == PointerType.Stylus || c.type == PointerType.Eraser

/** Pega de rotação: acima do meio do lado de cima da imagem, a [dist] (unidades da folha). */
private fun rotateHandleProject(f: ImageData, dist: Float): Point {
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
private fun hitFloating(f: ImageData, v: ViewTransform, pos: Offset, slop: Float): Int {
    val handle = v.projectToScreen(rotateHandleProject(f, slop / v.scale))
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

/** Balde com fecho automático de frestas: se o preenchimento sair a cobrir quase a folha toda, repete com frestas maiores. */
private fun fillWithRetry(project: Project, sw: Int, sh: Int, p: Point, color: Int, gap0: Int, grow: Int): BrushStroke? {
    var gap = gap0
    var best: BrushStroke? = null
    for (attempt in 0..2) {
        val r = computeFill(project, sw, sh, p.x, p.y, color, gap, grow) ?: return best
        best = r
        if (fillCoverage(r, sw, sh) < 0.85f || gap >= 24) return r
        gap = (gap * 2).coerceIn(8, 24)
    }
    return best
}

/** Carrega uma imagem de referência (reduzida a no máximo ~2048 px para poupar memória). */
private suspend fun loadReference(context: Context, uri: Uri): ImageBitmap? = withContext(Dispatchers.IO) {
    try {
        val bounds = BitmapFactory.Options().apply { inJustDecodeBounds = true }
        context.contentResolver.openInputStream(uri)?.use { BitmapFactory.decodeStream(it, null, bounds) }
        var sample = 1
        while (bounds.outWidth / sample > 2048 || bounds.outHeight / sample > 2048) sample *= 2
        val opts = BitmapFactory.Options().apply { inSampleSize = sample }
        context.contentResolver.openInputStream(uri)?.use { BitmapFactory.decodeStream(it, null, opts) }?.asImageBitmap()
    } catch (e: Exception) {
        null
    }
}

private suspend fun persist(store: ProjectStore, meta: ProjectMeta, fps: Int, project: Project): Boolean =
    // NonCancellable: se o projeto muda durante a gravação, esta acaba e só depois corre a seguinte (nunca duas ao mesmo tempo).
    withContext(Dispatchers.IO + kotlinx.coroutines.NonCancellable) {
        try {
            store.save(meta.copy(fps = fps, modifiedAt = System.currentTimeMillis()), project)
            store.saveRig(meta.id, rigTexts(project))
            val tw = 360
            val th = (tw.toFloat() * meta.height / meta.width).roundToInt().coerceAtLeast(1)
            val bmp = renderComposite(project, project.currentFrame, meta.width, meta.height, tw, th, PaperColor, useCache = false)
            store.saveThumbnail(meta.id, bmp.asAndroidBitmap())
            true
        } catch (e: Exception) {
            false
        }
    }

/** Ossos e keyframes dos layers de desenho que têm ossos (texto do motor C++). */
private fun rigTexts(project: Project): Map<Long, String> {
    val out = LinkedHashMap<Long, String>()
    for (l in project.layers) if (NativeRig.nHasBones(l.id)) out[l.id] = RigArt.withBind(l.id, NativeRig.toText(l.id))
    return out
}

private suspend fun persistCamera(store: ProjectStore, id: String, camera: CameraTrack) {
    withContext(Dispatchers.IO) {
        try {
            store.saveCamera(id, camera)
        } catch (e: Exception) {
            // o próximo guardar tenta de novo
        }
    }
}

/** Botão só com ícone, sobre a folha (laço): sem texto. */
@Composable
private fun OverlayIconChip(
    icon: ImageVector,
    description: String,
    modifier: Modifier = Modifier,
    selected: Boolean = false,
    danger: Boolean = false,
    iconRotation: Float = 0f,
    onClick: () -> Unit,
) {
    val shape = RoundedCornerShape(10.dp)
    Box(
        modifier.size(36.dp).clip(shape)
            .background(if (selected) StudioColors.Accent else StudioColors.Surface.copy(alpha = 0.8f))
            .border(1.dp, if (selected) StudioColors.Accent else StudioColors.Outline, shape)
            .combinedClickable(onClick = onClick),
        contentAlignment = Alignment.Center,
    ) {
        Icon(
            icon, description, tint = if (danger) StudioColors.Danger else Color.White,
            modifier = Modifier.size(20.dp).rotate(iconRotation),
        )
    }
}

@Composable
fun AnimationEditor(meta: ProjectMeta, initial: Project, store: ProjectStore, onClose: () -> Unit) {
    val context = LocalContext.current
    val prefs = remember { Prefs(context) }
    // Tablet (menor lado >= 600 dp): barra nova em baixo. Telemóvel: interface antiga (barra no topo/fundo + painel de ferramentas ao lado).
    val tablet = LocalConfiguration.current.smallestScreenWidthDp >= 600
    val st = remember {
        EditorState(initial).also {
            it.penOnly = prefs.penOnly
            it.palmReject = prefs.palmReject
            it.timelineBottom = prefs.timelineBottom
            it.toolsRight = prefs.toolsRight
            it.stabilizer = prefs.stabilizer
            it.smoothing = prefs.smoothing
            it.gpuInk = prefs.gpuInk
        }
    }
    val task = remember { TaskProgress() }
    var fps by remember { mutableIntStateOf(meta.fps) }
    var sheetW by remember { mutableIntStateOf(meta.width) }
    var sheetH by remember { mutableIntStateOf(meta.height) }
    var expanded by remember { mutableStateOf(false) }
    var topBarHeightPx by remember { mutableIntStateOf(0) }
    var canvasSize by remember { mutableStateOf(IntSize.Zero) }
    var canvasRoot by remember { mutableStateOf(Offset.Zero) }
    var rootSize by remember { mutableStateOf(IntSize.Zero) }
    var dialog by remember { mutableStateOf<EditorDialog?>(null) }
    var sidePanel by remember { mutableStateOf<SidePanel?>(null) }
    var dragPos by remember { mutableStateOf<Offset?>(null) }
    var refImage by remember { mutableStateOf<ImageBitmap?>(null) }
    var refVisible by remember { mutableStateOf(true) }
    var refOffset by remember { mutableStateOf(Offset(40f, 120f)) }
    var refWidth by remember { mutableFloatStateOf(520f) }
    var refOpacity by remember { mutableFloatStateOf(0.85f) }
    var camera by remember { mutableStateOf(store.loadCamera(meta.id)) }
    var cameraMode by remember { mutableStateOf(false) }
    var camView by remember { mutableStateOf(false) }
    // Gravação da câmera (modo Perform): enquanto a animação toca, cada frame recebe o enquadramento que o dedo deixou.
    var camRec by remember { mutableStateOf(false) }
    var camRecFrom by remember { mutableStateOf(0L) }
    var camRecKey by remember { mutableStateOf<CameraKey?>(null) }
    var camClip by remember { mutableStateOf<CameraKey?>(null) }
    // Seleção por máscara (laço, retângulo, elipse, varinha): contorno até ser levantada (ver Selection.kt).
    val sel = remember { SelectionState() }
    val mesh = remember { MeshSession() }
    val rigUi = rememberRigUi(st)
    val rig = remember { RigSession() }
    // Rig vivo (ver RigArt): o estado do motor é global, por isso limpa-se ao abrir e ao fechar o projeto; os ossos guardados voltam ao abrir.
    var rigLoaded by remember(meta.id) { mutableStateOf(false) }
    DisposableEffect(meta.id) { onDispose { RigArt.clearAll(st.project) } }
    LaunchedEffect(meta.id) {
        val saved = withContext(Dispatchers.IO) { store.loadRig(meta.id) }
        withContext(Dispatchers.Default) {
            RigArt.clearAll(st.project)
            for ((id, t) in saved) NativeRig.fromText(id, RigArt.splitBind(id, t))
            for (l in st.project.layers) RigArt.ensureBind(st.project, l)
        }
        rigLoaded = true
        rigUi.rev++
    }
    // Se o frame de bind for apagado, o primeiro frame com desenho passa a ser o bind.
    LaunchedEffect(st.project.frameIds) {
        for (l in st.project.layers) {
            val b = RigArt.bindOf(l.id)
            if (b != null && b !in st.project.frameIds) { RigArt.clear(l.id); RigArt.ensureBind(st.project, l) }
        }
    }
    LaunchedEffect(rigUi.rev) {
        if (!rigLoaded) return@LaunchedEffect
        delay(400)
        withContext(Dispatchers.IO) { try { store.saveRig(meta.id, rigTexts(st.project)) } catch (e: Exception) { } }
    }
    val scope = rememberCoroutineScope()
    // Mover as barras (só no telemóvel): acompanham o dedo e assentam com animação no bordo mais próximo.
    val tlMove = remember { EdgeMove(scope) }
    val toolMove = remember { EdgeMove(scope) }
    var toolW by remember { mutableIntStateOf(0) }
    val density = LocalDensity.current
    val sideScroll = rememberScrollState()
    val sw = sheetW.toFloat()
    val sh = sheetH.toFloat()
    val curMeta = meta.copy(width = sheetW, height = sheetH)
    val baseName = remember(meta.name) { meta.name.replace(Regex("[^A-Za-z0-9_-]"), "_").ifBlank { "animacao" } }
    // Barra em baixo: sempre no tablet; no telemóvel conforme a preferência. Margem da barra ao bordo do ecrã.
    val barBottom = tablet || st.timelineBottom
    val barPad = if (tablet) 8.dp else 4.dp

    /** Enquadra a folha na área livre (fora das barras flutuantes) do espaço de trabalho, que ocupa o ecrã todo. */
    fun fitFree(w: Float, h: Float): ViewTransform {
        val barPx = topBarHeightPx + with(density) { barPad.toPx() * 2f }
        val topPx = if (tablet) with(density) { 56.dp.toPx() } else if (!barBottom) barPx else 0f
        val botPx = if (tablet) barPx else if (barBottom) barPx else 0f
        val sidePx = if (tablet) 0f else with(density) { (StudioDims.PanelWidth + 8.dp).toPx() }
        val left = if (!tablet && !st.toolsRight) sidePx else 0f
        val right = if (!tablet && st.toolsRight) sidePx else 0f
        val fw = canvasSize.width - left - right
        val fh = canvasSize.height - topPx - botPx
        val v = ViewTransform.fitSheet(w, h, fw, fh, 8f)
        return v.copy(tx = v.tx + left, ty = v.ty + topPx)
    }

    fun toast(msg: String) = Toast.makeText(context, msg, Toast.LENGTH_SHORT).show()
    fun close() {
        scope.launch {
            st.commitFloating()
            persistCamera(store, meta.id, camera)
            if (!persist(store, curMeta, fps, st.project)) toast("Não foi possível guardar o projeto")
            onClose()
        }
    }

    /** Câmara efetiva do frame atual (keyframe ou interpolada), com um ajuste; cria ou atualiza o keyframe. */
    fun editCamera(dx: Float, dy: Float, zoomF: Float, rotRad: Float) {
        val ids = st.project.frameIds
        val fid = st.project.currentFrameId
        val cur = (if (camRec) camRecKey else null) ?: camera.keys[fid]
            ?: CameraMath.at(ids, camera, st.project.currentFrame.toFloat(), sheetW.toFloat(), sheetH.toFloat())
        val nk = cur.copy(
            cx = cur.cx + dx, cy = cur.cy + dy,
            zoom = (cur.zoom / zoomF.coerceIn(0.5f, 2f)).coerceIn(0.1f, 20f),
            rotation = cur.rotation + rotRad,
        )
        camera = CameraMath.withKeyAtStart(ids, camera, fid, nk, sheetW.toFloat(), sheetH.toFloat())
        if (camRec) camRecKey = nk
    }

    /** Pára a gravação: suaviza e simplifica o que foi gravado em keyframes editáveis. */
    fun stopCamRecord() {
        if (!camRec) return
        camRec = false
        camRecKey = null
        st.playing = false
        camera = CameraMath.finishRecording(st.project.frameIds, camera, camRecFrom, st.project.currentFrameId, 2, sheetW.toFloat(), sheetH.toFloat())
    }

    fun startCamRecord() {
        if (st.project.frameCount < 2) { toast("Precisa de pelo menos 2 frames"); return }
        camView = false
        if (!st.playing) st.togglePlay()
        if (!st.playing) return
        val ids = st.project.frameIds
        val fid = st.project.currentFrameId
        val cur = camera.keys[fid] ?: CameraMath.at(ids, camera, st.project.currentFrame.toFloat(), sheetW.toFloat(), sheetH.toFloat())
        camera = CameraMath.withKeyAtStart(ids, camera, fid, cur, sheetW.toFloat(), sheetH.toFloat())
        camRecKey = cur
        camRecFrom = fid
        camRec = true
    }

    // Durante a gravação, cada frame que passa guarda o enquadramento atual; ao parar a reprodução a gravação acaba.
    LaunchedEffect(st.project.currentFrameId, camRec) {
        if (camRec && st.playing) camRecKey?.let { k -> camera = camera.withKey(st.project.currentFrameId, k) }
    }
    LaunchedEffect(st.playing) { if (!st.playing && camRec) stopCamRecord() }

    fun requestFill(p: Point) {
        if (st.busyFill) return
        val snapshot = st.project
        val layer = snapshot.layers.firstOrNull { it.id == st.activeLayerId }
        if (layer == null || !layer.visible) {
            toast("Escolha uma camada visível para preencher")
            return
        }
        st.busyFill = true
        scope.launch {
            val region = try {
                withContext(Dispatchers.Default) { fillWithRetry(snapshot, sheetW, sheetH, p, st.colorArgb, st.bucketGap, st.bucketGrow) }
            } catch (e: CancellationException) {
                st.busyFill = false
                throw e
            } catch (e: Throwable) {
                null
            }
            st.busyFill = false
            if (region == null) toast("Toque numa área dentro da folha, fora das linhas")
            else if (st.project.currentFrameId == snapshot.currentFrameId) st.edit { it.addFill(st.activeLayerId, region) }
        }
    }

    fun requestLift(poly: List<Point>) {
        if (st.busyLift) return
        val layer = st.project.layers.firstOrNull { it.id == st.activeLayerId }
        if (layer == null || !layer.visible) {
            toast("Escolha uma camada visível para selecionar")
            return
        }
        val snapshot = st.project
        val layerId = st.activeLayerId
        st.busyLift = true
        scope.launch {
            val res = try {
                withContext(Dispatchers.Default) { liftSelection(snapshot, layerId, sheetW, sheetH, poly) }
            } catch (e: CancellationException) {
                st.busyLift = false
                throw e
            } catch (e: Throwable) {
                null
            }
            st.busyLift = false
            if (res == null) {
                toast("Nada para selecionar nessa área da camada ativa")
            } else if (st.project.currentFrameId == snapshot.currentFrameId) {
                st.edit { it.addStroke(layerId, res.eraser) }
                st.beginFloating(res.image, layerId)
            }
        }
    }

    /** Faz uma nova seleção (forma ou varinha) e junta-a à atual conforme o modo (nova, somar, subtrair). */
    fun requestSelect(pts: List<Point>) {
        if (st.busyLift) return
        val snapshot = st.project
        val layerId = st.activeLayerId
        val layer = snapshot.layers.firstOrNull { it.id == layerId }
        if (sel.mode == SelMode.WAND && (layer == null || !layer.visible)) {
            toast("Escolha uma camada visível para a varinha")
            return
        }
        st.busyLift = true
        scope.launch {
            val ok = try {
                withContext(Dispatchers.Default) {
                    if (sel.mode == SelMode.WAND) sel.applyWand(snapshot, layerId, sheetW, sheetH, pts[0])
                    else sel.applyShape(sheetW, sheetH, pts)
                }
            } catch (e: CancellationException) {
                st.busyLift = false
                throw e
            } catch (e: Throwable) {
                false
            }
            st.busyLift = false
            if (!ok) toast("Nada selecionado")
        }
    }

    /** Operação na máscara (selecionar tudo, inverter, expandir, contrair, suavizar), fora da thread principal. */
    fun requestSelOp(action: SelectionState.() -> Boolean) {
        if (st.busyLift) return
        st.busyLift = true
        scope.launch {
            try {
                withContext(Dispatchers.Default) { sel.action() }
            } catch (e: CancellationException) {
                st.busyLift = false
                throw e
            } catch (e: Throwable) {
                // a máscara fica como estava
            }
            st.busyLift = false
        }
    }

    /** Levanta a seleção por máscara: passa a imagem flutuante e a região original é apagada. */
    fun requestLiftMarquee() {
        if (st.busyLift || sel.mask == null) return
        val layer = st.project.layers.firstOrNull { it.id == st.activeLayerId }
        if (layer == null || !layer.visible) {
            toast("Escolha uma camada visível para selecionar")
            return
        }
        val snapshot = st.project
        val layerId = st.activeLayerId
        st.busyLift = true
        scope.launch {
            val res = try {
                withContext(Dispatchers.Default) { sel.lift(snapshot, layerId, sheetW, sheetH) }
            } catch (e: CancellationException) {
                st.busyLift = false
                throw e
            } catch (e: Throwable) {
                null
            }
            st.busyLift = false
            if (res == null) {
                toast("Nada para levantar nessa área da camada ativa")
            } else if (st.project.currentFrameId == snapshot.currentFrameId) {
                st.edit { it.addStroke(layerId, res.eraser) }
                st.beginFloating(res.image, layerId)
                sel.clear()
            }
        }
    }

    // Fluxo simples: ao terminar a forma (laço, retângulo, elipse, varinha, "selecionar todos") a seleção levanta-se sozinha e já aparece a
    // caixa de transformação. Com Somar/Subtrair a máscara fica, para juntar mais áreas antes de tocar em "Mover".
    var autoLifted by remember { mutableStateOf<ByteArray?>(null) }
    LaunchedEffect(sel.mask, st.busyLift) {
        val m = sel.mask
        if (m != null && m !== autoLifted && !st.busyLift && st.floating == null && st.tool == Tool.LASSO && sel.op == SelOp.REPLACE) {
            autoLifted = m
            requestLiftMarquee()
        }
    }

    /** Apaga da camada ativa o que a seleção cobre. */
    fun deleteInsideMarquee() {
        if (st.busyLift || sel.mask == null) return
        val layer = st.project.layers.firstOrNull { it.id == st.activeLayerId }
        if (layer == null || !layer.visible) {
            toast("Escolha uma camada visível para apagar")
            return
        }
        val layerId = st.activeLayerId
        st.busyLift = true
        scope.launch {
            val e = try {
                withContext(Dispatchers.Default) { sel.eraser() }
            } catch (ex: CancellationException) {
                st.busyLift = false
                throw ex
            } catch (ex: Throwable) {
                null
            }
            st.busyLift = false
            if (e != null) st.edit { it.addStroke(layerId, e) }
        }
    }

    val pngLauncher = rememberLauncherForActivityResult(ActivityResultContracts.CreateDocument("image/png")) { uri ->
        if (uri != null) scope.launch {
            val ok = Exporter.exportPng(context, uri, st.project, st.project.currentFrame, sheetW, sheetH, camera)
            toast(if (ok) "PNG exportado" else "Falha ao exportar o PNG")
        }
    }
    val zipLauncher = rememberLauncherForActivityResult(ActivityResultContracts.CreateDocument("application/zip")) { uri ->
        if (uri != null) task.attach(scope.launch {
            task.start("A exportar o ZIP…")
            val ok = try {
                Exporter.exportZip(context, uri, st.project, sheetW, sheetH, baseName, camera) { d, t -> task.update(d, t, "Frame") }
            } finally { task.finish() }
            toast(if (ok) "ZIP exportado" else "Falha ao exportar o ZIP")
        })
    }
    val treeLauncher = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocumentTree()) { uri ->
        if (uri != null) task.attach(scope.launch {
            task.start("A exportar a sequência…")
            val ok = try {
                Exporter.exportSequence(context, uri, st.project, sheetW, sheetH, baseName, camera) { d, t -> task.update(d, t, "Frame") }
            } finally { task.finish() }
            toast(if (ok) "Sequência exportada" else "Falha ao exportar a sequência")
        })
    }
    val refLauncher = rememberLauncherForActivityResult(ActivityResultContracts.GetContent()) { uri ->
        if (uri != null) scope.launch {
            val img = loadReference(context, uri)
            if (img == null) toast("Não foi possível abrir a imagem") else { refImage = img; refVisible = true }
        }
    }
    // Importar imagem: entra como seleção flutuante na camada ativa, para ajustar (mover, escalar, rodar) e confirmar.
    val imageLauncher = rememberLauncherForActivityResult(ActivityResultContracts.GetContent()) { uri ->
        if (uri != null) scope.launch {
            val layer = st.project.layers.firstOrNull { it.id == st.activeLayerId }
            if (layer == null || !layer.visible) {
                toast("Escolha uma camada visível para importar")
                return@launch
            }
            val img = MediaImport.loadImage(context, uri, sheetW, sheetH)
            if (img == null) {
                toast("Não foi possível abrir a imagem")
            } else {
                cameraMode = false
                camView = false
                st.selectTool(Tool.LASSO)
                sidePanel = SidePanel.LASSO
                st.beginFloating(img, st.activeLayerId)
                toast("Ajuste a imagem e confirme")
            }
        }
    }
    // Importar vídeo: um frame novo por imagem extraída, ao ritmo do projeto (sem limite de frames), com percentagem e cancelar.
    val videoLauncher = rememberLauncherForActivityResult(ActivityResultContracts.GetContent()) { uri ->
        if (uri != null) task.attach(scope.launch {
            val target = st.project.layers.firstOrNull { it.id == st.activeLayerId && it.kind == LayerKind.DRAWING }?.id
                ?: st.project.layers.lastOrNull { it.kind == LayerKind.DRAWING }?.id
            if (target == null) {
                toast("Precisa de uma camada de desenho")
                return@launch
            }
            task.start("A importar o vídeo…")
            val frames = try {
                MediaImport.loadVideoFrames(context, uri, fps, sheetW, sheetH) { d, t -> task.update(d, t, "Frame") }
            } finally { task.finish() }
            if (frames.isEmpty()) {
                toast("Não foi possível ler o vídeo")
            } else {
                st.commitFloating()
                st.edit { it.importImages(target, frames) }
                toast("${frames.size} frames importados")
            }
        })
    }
    val videoExportLauncher = rememberLauncherForActivityResult(ActivityResultContracts.CreateDocument("video/mp4")) { uri ->
        if (uri != null) task.attach(scope.launch {
            st.commitFloating()
            task.start("A exportar o vídeo…")
            val ok = try {
                VideoExporter.export(context, uri, st.project, camera, fps, sheetW, sheetH) { d, t -> task.update(d, t, "Frame") }
            } finally { task.finish() }
            toast(if (ok) "Vídeo exportado" else "Falha ao exportar o vídeo")
        })
    }
    TaskProgressDialog(task)

    BackHandler { if (mesh.active) mesh.cancel() else if (rig.active) rig.close() else close() }
    LaunchedEffect(st.activeLayerId) { if (rig.active && rig.layer != st.activeLayerId) rig.close() }

    // Se o frame muda com a malha aberta, a deformação fica fixa no frame onde começou e a malha fecha.
    LaunchedEffect(st.project.currentFrame) {
        if (mesh.active && st.project.currentFrame != mesh.frameIndex) {
            mesh.frameChanged()
            toast("Malha aplicada ao frame onde começou")
        }
    }

    LaunchedEffect(st.project, fps, sheetW, sheetH, st.playing) {
        if (st.playing) return@LaunchedEffect   // durante a reprodução o projeto não muda: grava-se ao parar
        delay(400)
        if (!persist(store, curMeta, fps, st.project)) toast("Não foi possível guardar o projeto")
    }

    LaunchedEffect(camera) {
        delay(300)
        persistCamera(store, meta.id, camera)
    }

    LaunchedEffect(canvasSize, topBarHeightPx) {
        if (canvasSize.width > 0 && topBarHeightPx > 0 && !st.fitted) {
            st.view = fitFree(sw, sh)
            st.fitted = true
        }
    }

    LaunchedEffect(st.playing, fps) {
        if (!st.playing) return@LaunchedEffect
        var dir = 1
        val interval = 1000L / fps.coerceAtLeast(1)
        while (st.playing) {
            delay(interval)
            val step = nextPlaybackStep(st.project.currentFrame, st.project.frameCount, st.playMode, dir)
            dir = step.direction
            st.project = st.project.select(step.index)
            if (step.finished) st.playing = false
        }
    }

    // Ações comuns às duas interfaces.
    val toggleCamera: () -> Unit = {
        st.commitFloating()
        if (camRec) stopCamRecord()
        cameraMode = !cameraMode
        if (!cameraMode) camView = false
    }
    val onToolTap: (Tool) -> Unit = { t ->
        when {
            mesh.active -> toast("Termine a malha: Aplicar ou Cancelar")
            rig.active -> toast("Feche o rigging primeiro")
            // Laço: abre o painel da seleção.
            t == Tool.LASSO && st.tool == Tool.LASSO && sidePanel == SidePanel.LASSO -> {
                st.commitFloating(); sel.clear(); sidePanel = null; st.selectTool(Tool.BRUSH)
            }
            t == Tool.LASSO -> { st.selectTool(Tool.LASSO); sidePanel = SidePanel.LASSO }
            // Outra ferramenta: o painel da seleção sai (suavemente) e a seleção em curso fica fixa.
            t == st.tool && (t == Tool.BRUSH || t == Tool.ERASER) -> { sidePanel = null; dialog = EditorDialog.BrushLibrary(t) }
            else -> { sidePanel = null; sel.clear(); st.commitFloating(); st.selectTool(t) }
        }
    }
    val onToolLibrary: (Tool) -> Unit = { t ->
        if (t == Tool.BRUSH || t == Tool.ERASER) { st.selectTool(t); dialog = EditorDialog.BrushLibrary(t) }
    }
    val onToolSettings: (Tool) -> Unit = { t ->
        st.selectTool(t)
        dialog = if (t == Tool.BRUSH || t == Tool.ERASER) EditorDialog.BrushSettings(t) else null
    }
    val onSwatchDrop: (Offset) -> Unit = { p ->
        dragPos = null
        // Largar a tinta sobre a folha pinta a região em que se largou (como no Procreate).
        val local = Offset(p.x - canvasRoot.x, p.y - canvasRoot.y)
        if (!cameraMode && local.x in 0f..canvasSize.width.toFloat() && local.y in 0f..canvasSize.height.toFloat()) {
            requestFill(st.view.screenToProject(Point(local.x, local.y)))
        }
    }

    // O painel da seleção não substitui a barra de ferramentas e só sai ao tocar outra vez no botão do laço (ou noutra ferramenta).
    val selectionPanel: @Composable () -> Unit = {
        SelectionPanel(
            sel = sel,
            hasFloating = st.floating != null,
            canPaste = st.clipImage != null,
            perspectiveOn = st.quad != null,
            busy = st.busyLift,
            // Tocar no ícone do laço fixa a seleção, fecha o painel e volta à barra de ferramentas.
            onClose = { st.commitFloating(); sel.clear(); sidePanel = null; st.selectTool(Tool.BRUSH) },
            onSelectAll = { st.commitFloating(); requestSelOp { selectAll(sheetW, sheetH) } },
            onSelectNone = { st.commitFloating(); sel.clear() },
            onLift = { requestLiftMarquee() },
            onDeleteInside = { deleteInsideMarquee() },
            onInvert = { requestSelOp { invert() } },
            onGrow = { requestSelOp { resize(2) } },
            onShrink = { requestSelOp { resize(-2) } },
            onSmooth = { requestSelOp { smooth(2) } },
            onCopy = { st.copyFloating(); toast("Copiado") },
            onPaste = { st.pasteClip(st.view.screenToProject(Point(canvasSize.width / 2f, canvasSize.height / 2f))) },
            onFlipH = { st.flipFloatingH() },
            onFlipV = { st.flipFloatingV() },
            onPerspective = { st.togglePerspective() },
            onMesh = { rig.close(); sel.clear(); sidePanel = null; mesh.begin(st, scope, sheetW, sheetH) { toast(it) } },
        )
    }
    val selAnim: @Composable () -> Unit = {
        val dirSign = if (tablet || !st.toolsRight) -1 else 1
        AnimatedVisibility(
            visible = sidePanel != null,
            enter = fadeIn(tween(220)) + slideInHorizontally(tween(220)) { w -> dirSign * w / 2 },
            exit = fadeOut(tween(340)) + slideOutHorizontally(tween(340)) { w -> dirSign * w / 2 },
        ) { Box(Modifier.padding(horizontal = 6.dp).verticalScroll(rememberScrollState())) { selectionPanel() } }
    }

    // Câmara do frame atual (para o enquadramento de edição) e a que se vê ao reproduzir ou em "ver pela câmara".
    val camKey = CameraMath.at(st.project.frameIds, camera, st.project.currentFrame.toFloat(), sw, sh)
    val previewMatrix = if ((camView || (st.playing && !camRec)) && !camera.isEmpty) affineMatrix(camKey.outputAffine(sw, sh)) else null
    // Trajetória do centro da câmera entre keyframes (calculada no C++), só no modo câmera.
    val camPath = remember(cameraMode, camera, st.project.frameIds) {
        if (cameraMode) CameraMath.pathPoints(st.project.frameIds, camera) else FloatArray(0)
    }

    // Contorno da seleção por máscara como um só caminho (reconstruído só quando a máscara muda).
    val selPath = remember(sel.outline) {
        val ol = sel.outline
        val p = Path()
        var i = 0
        while (i + 3 < ol.size) { p.moveTo(ol[i], ol[i + 1]); p.lineTo(ol[i + 2], ol[i + 3]); i += 4 }
        p
    }

    // Altura ocupada pela barra (com a margem), em dp: o resto do ecrã é espaço de trabalho.
    val barDp = with(density) { topBarHeightPx.toDp() } + barPad * 2
    Box(Modifier.fillMaxSize().background(StudioColors.Workspace).onSizeChanged { rootSize = it }) {
        run {
            run {
                Box(
                    // Espaço de trabalho infinito: ocupa o ecrã todo e a folha flutua nele. As barras ficam por cima, fixas.
                    Modifier.fillMaxSize().clipToBounds().background(StudioColors.Workspace)
                        .onSizeChanged { canvasSize = it }
                        .onGloballyPositioned { canvasRoot = it.positionInRoot() }
                ) {
                    // Folha branca sobre o espaço de trabalho escuro.
                    Canvas(Modifier.fillMaxSize()) {
                        val v = st.view
                        withTransform({ applyView(v) }) {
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
                        withTransform({ applyView(v) }) {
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
                                val rh = rotateHandleProject(fl, 28f / v.scale)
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
                    // Traço ao vivo na GPU: camada transparente por cima da folha e por baixo da camada de toque.
                    if (st.gpuInk) GpuInkLayer(st, Modifier.fillMaxSize())
                    // Entrada: 1 dedo/caneta usa a ferramenta; 2 dedos navegam (ou transformam a seleção flutuante).
                    Box(
                        Modifier.fillMaxSize().pointerInput(Unit) {
                            awaitEachGesture {
                                val down = awaitFirstDown(requireUnconsumed = false)
                                if (rig.active && !cameraMode && !st.playing) {
                                    rigGesture(down, rig, st, rigUi) { toast(it) }
                                    return@awaitEachGesture
                                }
                                if (mesh.active && !cameraMode && !st.playing) {
                                    meshGesture(down, mesh, st)
                                    return@awaitEachGesture
                                }
                                if (st.playing && !(camRec && cameraMode)) {
                                    do { val e = awaitPointerEvent() } while (e.changes.any { it.pressed })
                                    return@awaitEachGesture
                                }
                                // Modo câmara: um dedo move o enquadramento; dois dedos ampliam e rodam. Cada gesto cria/atualiza o keyframe.
                                if (cameraMode) {
                                    var last = down.position
                                    down.consume()
                                    // Alças do enquadramento (como no Rough Animator): cantos esticam (escala), setas fora dos cantos rodam; o resto move.
                                    var handle = 0  // 1 = escala, 2 = rodar
                                    var pivot = Offset.Zero
                                    val ck = CameraMath.at(st.project.frameIds, camera, st.project.currentFrame.toFloat(), sw, sh)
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
                                val downIsPen = isPen(down)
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
                                            hitFloating(f0, st.view, down.position, 26.dp.toPx())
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
                                do {
                                    val event = awaitPointerEvent()
                                    val penDown = event.changes.any { it.pressed && isPen(it) }
                                    // Rejeição de palma: se a caneta aparece, o toque que começou antes é ignorado.
                                    if (st.palmReject && !downIsPen && penDown) {
                                        if (drawing) { drawing = false; st.activePoints.clear(); st.liveCancel() }
                                        rejected = true
                                    }
                                    if (rejected) {
                                        event.changes.forEach { it.consume() }
                                        continue
                                    }
                                    val changes = if (st.palmReject && downIsPen) event.changes.filter { isPen(it) } else event.changes
                                    val pressedCount = changes.count { it.pressed }
                                    if (pressedCount >= 2) {
                                        multi = true
                                        if (drawing) { drawing = false; st.activePoints.clear(); st.liveCancel() }
                                    }
                                    val navigating = pressedCount >= 2 || (navOnly && pressedCount >= 1)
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
                    // Régua e ferramentas de apoio: desenho das réguas com as pegas, e o botão (do lado oposto ao das ferramentas).
                    if (!cameraMode) {
                        RulerOverlay(st)
                        RulerControls(
                            st, onOpen = { dialog = EditorDialog.Ruler },
                            modifier = Modifier.align(if (st.toolsRight && !tablet) Alignment.BottomStart else Alignment.BottomEnd)
                                .padding(horizontal = 8.dp, vertical = 10.dp + (if (barBottom) barDp else 0.dp)),
                        )
                    }
                    // Telemóvel: botão único de Malha/Rigging num canto livre (o oposto ao das ferramentas), longe da régua.
                    if (!tablet && !cameraMode) {
                        MeshRigButton(
                            meshActive = mesh.active, rigActive = rig.active, rigLabel = rigUi.label(), rigColor = Color(rigUi.color),
                            onMesh = { rig.close(); sel.clear(); sidePanel = null; mesh.begin(st, scope, sheetW, sheetH) { toast(it) } },
                            onRig = { sel.clear(); sidePanel = null; rig.open(st, rigUi) },
                            onExit = { if (mesh.active) mesh.cancel() else rig.close() },
                            modifier = Modifier.align(if (st.toolsRight) Alignment.TopStart else Alignment.TopEnd)
                                .padding(horizontal = 8.dp, vertical = 8.dp + (if (!barBottom) barDp else 0.dp)),
                            menuAlignEnd = !st.toolsRight,
                        )
                    }
                    // Câmara: painel por cima da folha, fora das barras.
                    if (cameraMode) {
                        val curKey = camera.keys[st.project.currentFrameId]
                        val shown = curKey ?: camKey
                        CameraPanel(
                            hasKey = curKey != null,
                            values = { f -> shown.read(f, sw, sh) },
                            viewThroughCamera = camView,
                            ease = curKey?.ease ?: 0,
                            smooth = curKey?.smooth ?: false,
                            turns = curKey?.turns ?: 0,
                            shakeLevel = CameraMath.shakeLevel(camera, st.project.currentFrameId),
                            recording = camRec,
                            canPaste = camClip != null,
                            onAddKey = {
                                val fid = st.project.currentFrameId
                                camera = CameraMath.withKeyAtStart(st.project.frameIds, camera, fid, camera.keys[fid] ?: camKey, sw, sh)
                            },
                            onDeleteKey = { camera = camera.withoutKey(st.project.currentFrameId) },
                            onCopyKey = { camClip = camera.keys[st.project.currentFrameId] },
                            onPasteKey = {
                                val k = camClip
                                if (k != null) camera = CameraMath.withKeyAtStart(st.project.frameIds, camera, st.project.currentFrameId, k, sw, sh)
                            },
                            onDelta = { f, d ->
                                val fid = st.project.currentFrameId
                                val cur = camera.keys[fid]
                                    ?: CameraMath.at(st.project.frameIds, camera, st.project.currentFrame.toFloat(), sw, sh)
                                camera = CameraMath.withKeyAtStart(st.project.frameIds, camera, fid, cur.with(f, cur.read(f, sw, sh) + d, sw, sh), sw, sh)
                            },
                            onToggleView = { camView = !camView },
                            onEase = { e -> camera = camera.updateKey(st.project.currentFrameId) { it.copy(ease = e) } },
                            onSmooth = { camera = camera.updateKey(st.project.currentFrameId) { it.copy(smooth = !it.smooth) } },
                            onTurns = { d -> camera = camera.updateKey(st.project.currentFrameId) { it.copy(turns = (it.turns + d).coerceIn(-8, 8)) } },
                            onShake = { camera = CameraMath.cycleShake(st.project.frameIds, camera, st.project.currentFrameId) },
                            onReset = { camera = camera.updateKey(st.project.currentFrameId) { it.copy(cx = sw / 2f, cy = sh / 2f, zoom = 1f, rotation = 0f) } },
                            onRecord = { if (camRec) stopCamRecord() else startCamRecord() },
                            onClose = { stopCamRecord(); cameraMode = false; camView = false },
                            modifier = Modifier.align(Alignment.TopCenter)
                                .padding(top = if (tablet) 64.dp else 8.dp + (if (!barBottom) barDp else 0.dp)),
                        )
                    }
                    // Estado solto, sem cartão: só o zoom e os avisos de trabalho em curso.
                    Row(
                        Modifier.align(Alignment.BottomCenter).padding(bottom = 6.dp + (if (barBottom) barDp else 0.dp)),
                        horizontalArrangement = Arrangement.spacedBy(8.dp),
                    ) {
                        Text("${(st.view.scale * 100f).roundToInt()}%", style = StudioType.Number.copy(fontSize = 11.sp, color = Color.White.copy(alpha = 0.7f)))
                        if (st.busyFill) Text("A PREENCHER…", style = StudioType.Caption.copy(fontSize = 9.sp, color = StudioColors.Accent))
                        if (st.busyLift) Text("A SELECIONAR…", style = StudioType.Caption.copy(fontSize = 9.sp, color = StudioColors.Accent))
                    }
                }
            }
        }
        if (mesh.active) {
            // Painel da malha: flutua à esquerda, por cima da folha e acima da barra de baixo.
            Box(
                Modifier.fillMaxSize().padding(top = if (tablet) 64.dp else 64.dp + (if (!barBottom) barDp else 0.dp), bottom = if (barBottom) barDp else 0.dp),
                contentAlignment = if (!tablet && !st.toolsRight) Alignment.CenterEnd else Alignment.CenterStart,
            ) { Box(Modifier.padding(horizontal = 6.dp).verticalScroll(rememberScrollState())) { MeshPanel(mesh) } }
        }
        if (rig.active) {
            // Painel do rigging: no mesmo sítio que o da malha.
            Box(
                Modifier.fillMaxSize().padding(top = if (tablet) 64.dp else 64.dp + (if (!barBottom) barDp else 0.dp), bottom = if (barBottom) barDp else 0.dp),
                contentAlignment = if (!tablet && !st.toolsRight) Alignment.CenterEnd else Alignment.CenterStart,
            ) { Box(Modifier.padding(horizontal = 6.dp).verticalScroll(rememberScrollState())) { RigPanel(rig, rigUi, st) { toast(it) } } }
        }
        if (tablet) {
            // Painel da seleção (laço): flutua à esquerda, por cima da folha e acima da barra de baixo; entra e sai suavemente.
            Box(
                Modifier.fillMaxSize().padding(top = 64.dp, bottom = barDp),
                contentAlignment = Alignment.CenterStart,
            ) { selAnim() }
            // Botões soltos nos cantos de cima: menu, centrar a folha e o botão único de malha/rigging.
            FloatingCell(Modifier.align(Alignment.TopStart).padding(8.dp), onClick = { dialog = EditorDialog.Menu }) {
                MenuGlyph(it, Modifier.size(StudioDims.Icon))
            }
            FloatingCell(Modifier.align(Alignment.TopCenter).padding(8.dp), onClick = { st.view = fitFree(sw, sh) }) {
                Icon(Icons.Default.FitScreen, "Centrar a folha", tint = it, modifier = Modifier.size(StudioDims.Icon))
            }
            MeshRigButton(
                meshActive = mesh.active, rigActive = rig.active, rigLabel = rigUi.label(), rigColor = Color(rigUi.color),
                onMesh = { rig.close(); sel.clear(); sidePanel = null; mesh.begin(st, scope, sheetW, sheetH) { toast(it) } },
                onRig = { sel.clear(); sidePanel = null; rig.open(st, rigUi) },
                onExit = { if (mesh.active) mesh.cancel() else rig.close() },
                modifier = Modifier.align(Alignment.TopEnd).padding(8.dp),
            )
            StudioBottomBar(
                st = st, sw = sheetW, sh = sheetH, fps = fps, expanded = expanded,
                cameraActive = cameraMode, cameraKeys = camera.keys.keys,
                onLayerMenu = { dialog = EditorDialog.AddLayer },
                onFps = { dialog = EditorDialog.FpsEdit },
                onCamera = toggleCamera,
                onToolTap = onToolTap, onToolLibrary = onToolLibrary, onToolSettings = onToolSettings,
                onColor = { dialog = EditorDialog.ColorPicker(it) },
                onSwatchDrag = { dragPos = it },
                onSwatchDrop = onSwatchDrop,
                onSwatchCancel = { dragPos = null },
                onLayerOptions = { dialog = EditorDialog.LayerOptions(it.id) },
                onMoveLayer = { id, delta -> st.edit { p -> p.moveLayer(id, delta) } },
                onFrameOptions = { dialog = EditorDialog.FrameActions(it) },
                modifier = Modifier.align(Alignment.BottomCenter).padding(barPad).fillMaxWidth()
                    .onSizeChanged { topBarHeightPx = it.height },
            )
        } else {
            // Barra da timeline: flutua por cima do espaço de trabalho, ocupa só o que precisa e a folha nunca a tapa.
            Box(
                Modifier.align(if (barBottom) Alignment.BottomCenter else Alignment.TopCenter).padding(barPad)
                    .offset { IntOffset(0, tlMove.off.value.roundToInt()) }
            ) {
                TopBar(
                    st = st, sw = sheetW, sh = sheetH, expanded = expanded,
                    onMenu = { dialog = EditorDialog.Menu },
                    onLayerMenu = { dialog = EditorDialog.AddLayer },
                    onCamera = toggleCamera,
                    onFit = { st.view = fitFree(sw, sh) },
                    onStudio = { toast("Modo Studio: em breve") },
                    onReference = { if (refImage == null) refLauncher.launch("image/*") else refVisible = !refVisible },
                    onReferenceLong = { refLauncher.launch("image/*") },
                    refActive = refImage != null && refVisible,
                    onLayerOptions = { dialog = EditorDialog.LayerOptions(it.id) },
                    onMoveLayer = { id, delta -> st.edit { p -> p.moveLayer(id, delta) } },
                    onFrameOptions = { dialog = EditorDialog.FrameActions(it) },
                    modifier = Modifier.onSizeChanged { topBarHeightPx = it.height },
                    cameraActive = cameraMode,
                    cameraKeys = camera.keys.keys,
                )
                // Pega para mover a barra: na ponta direita, a meio da altura, sobre a linha da borda.
                val barTotal = topBarHeightPx + with(density) { barPad.toPx() * 2f }
                MoveTab(
                    vertical = true,
                    onStart = { tlMove.start() },
                    onDrag = { _, dy -> tlMove.drag(dy, barBottom, barTotal, rootSize.height.toFloat()) },
                    onEnd = {
                        tlMove.release(barBottom, barTotal, rootSize.height.toFloat()) { b ->
                            st.timelineBottom = b; prefs.timelineBottom = b
                        }
                    },
                    modifier = Modifier.align(Alignment.CenterEnd).offset(x = 4.dp),
                )
            }
            // Barra de ferramentas: fica sempre visível. O painel da seleção abre ao lado dela (do lado de dentro) e sai suavemente.
            Box(
                Modifier.fillMaxSize().padding(top = if (!barBottom) barDp else 0.dp, bottom = if (barBottom) barDp else 0.dp),
                contentAlignment = if (st.toolsRight) Alignment.CenterEnd else Alignment.CenterStart,
            ) {
                Row(verticalAlignment = Alignment.CenterVertically) {
                if (st.toolsRight) selAnim()
                Box(
                    Modifier.offset { IntOffset(toolMove.off.value.roundToInt(), 0) }.onSizeChanged { toolW = it.width },
                ) {
                    // Pega para mover o painel: no meio do topo, sobre a linha da borda.
                    MoveTab(
                        vertical = false,
                        onStart = { toolMove.start() },
                        onDrag = { dx, _ -> toolMove.drag(dx, st.toolsRight, toolW.toFloat(), rootSize.width.toFloat()) },
                        onEnd = {
                            toolMove.release(st.toolsRight, toolW.toFloat(), rootSize.width.toFloat()) { r ->
                                st.toolsRight = r; prefs.toolsRight = r
                            }
                        },
                        modifier = Modifier.align(Alignment.TopCenter).offset(y = (-7).dp),
                    )
                Box(Modifier.verticalScroll(sideScroll)) {
                    ToolPanel(
                        st = st,
                        onToolTap = onToolTap, onToolLibrary = onToolLibrary, onToolSettings = onToolSettings,
                        onAddFrame = { st.edit { p -> p.insertFrameAt(p.currentFrame + 1) } },
                        onPlayLong = { dialog = EditorDialog.FpsEdit },
                        onColor = { dialog = EditorDialog.ColorPicker(it) },
                        onSwatchDrag = { dragPos = it },
                        onSwatchDrop = onSwatchDrop,
                        onSwatchCancel = { dragPos = null },
                    )
                }
                }
                if (!st.toolsRight) selAnim()
                }
            }
        }
        // Pega da timeline: aba colada à barra (1 dp sobreposta para não haver folga), do lado de dentro do ecrã.
        val tabGap = with(density) { barPad.roundToPx() - 1.dp.roundToPx() }
        val tlOffY = tlMove.off.value.roundToInt()
        if (barBottom) {
            ExpandTab(
                expanded = expanded, atBottom = true, onSet = { expanded = it },
                modifier = Modifier.align(Alignment.BottomCenter).offset { IntOffset(0, -(topBarHeightPx + tabGap) + tlOffY) },
            )
        } else {
            ExpandTab(
                expanded = expanded, atBottom = false, onSet = { expanded = it },
                modifier = Modifier.align(Alignment.TopCenter).offset { IntOffset(0, topBarHeightPx + tabGap + tlOffY) },
            )
        }
        val ref = refImage
        if (ref != null && refVisible) {
            ReferenceWindow(
                image = ref, offset = refOffset, widthPx = refWidth, opacity = refOpacity, container = rootSize,
                onMove = { d -> refOffset = Offset(refOffset.x + d.x, refOffset.y + d.y) },
                onResize = { dx -> refWidth = (refWidth + dx).coerceIn(160f, rootSize.width * 0.8f) },
                onCycleOpacity = { refOpacity = if (refOpacity < 0.7f) 0.8f else if (refOpacity < 0.9f) 1f else 0.55f },
                onClose = { refVisible = false },
            )
        }
        val dp0 = dragPos
        if (dp0 != null) {
            Box(
                Modifier.offset { IntOffset(dp0.x.roundToInt() - 15.dp.roundToPx(), dp0.y.roundToInt() - 15.dp.roundToPx()) }
                    .size(30.dp).clip(CircleShape).background(Color(st.colorArgb)).border(3.dp, Color.White, CircleShape)
            )
        }
    }

    when (val d = dialog) {
        null -> {}
        EditorDialog.Ruler -> RulerPicker(st, canvasSize) { dialog = null }
        EditorDialog.Menu -> MainMenu(
            penOnly = st.penOnly, palmReject = st.palmReject,
            onPenOnly = { st.penOnly = it; prefs.penOnly = it },
            onPalm = { st.palmReject = it; prefs.palmReject = it },
            gpuInk = st.gpuInk,
            onGpuInk = { st.gpuInk = it; prefs.gpuInk = it; if (!it) st.gpu.cancel() },
            onGrid = { dialog = EditorDialog.Grid },
            onResolution = { dialog = EditorDialog.Resolution },
            onOrganize = { if (tablet) { dialog = null; toast("No tablet a barra fica sempre em baixo") } else dialog = EditorDialog.Organize },
            onImportImage = { dialog = null; imageLauncher.launch("image/*") },
            onImportVideo = { dialog = null; videoLauncher.launch("video/*") },
            onExportVideo = { dialog = null; videoExportLauncher.launch("$baseName.mp4") },
            onExportPng = { dialog = null; pngLauncher.launch("${baseName}_${st.project.currentFrame + 1}.png") },
            onExportSequence = { dialog = null; treeLauncher.launch(null) },
            onExportZip = { dialog = null; zipLauncher.launch("$baseName.zip") },
            onBack = { dialog = null; close() },
            onDismiss = { dialog = null },
        )
        is EditorDialog.ColorPicker -> ColorPickerDialog(
            initialMethod = d.method, initial = st.colorArgb, recents = st.recentColors,
            onConfirm = { c ->
                st.colorArgb = c
                st.recentColors.remove(c)
                st.recentColors.add(0, c)
                while (st.recentColors.size > 8) st.recentColors.removeAt(st.recentColors.lastIndex)
                dialog = null
            },
            onDismiss = { dialog = null },
        )
        EditorDialog.AddLayer -> LayerMenuDialog(
            onLayer = { st.addLayer(LayerKind.DRAWING); dialog = null },
            onScenery = { st.addLayer(LayerKind.SCENERY); dialog = null },
            onDuplicate = { st.duplicateLayer(st.activeLayerId); dialog = null },
            onOnion = { dialog = EditorDialog.Onion },
            onDismiss = { dialog = null },
        )
        is EditorDialog.LayerOptions -> {
            val l = st.project.layers.firstOrNull { it.id == d.layerId }
            if (l == null) dialog = null else LayerOptionsDialog(
                layer = l,
                canSeparate = l.kind == LayerKind.SCENERY && l.drawingAt(st.project.currentFrameId) != null,
                canDelete = st.project.layers.size > 1,
                onApply = { n, o, vis ->
                    st.edit { p ->
                        var q = p
                        if (n.trim() != l.name) q = q.renameLayer(l.id, n)
                        if (o != l.opacityPercent) q = q.setLayerOpacity(l.id, o)
                        if (vis != l.visible) q = q.toggleLayerVisible(l.id)
                        q
                    }
                    dialog = null
                },
                onSeparate = { st.edit { p -> p.separateSceneryFromCurrent(l.id) }; dialog = null },
                onDelete = { st.deleteLayer(l.id); dialog = null },
                onDismiss = { dialog = null },
            )
        }
        is EditorDialog.FrameActions -> {
            val i = d.index
            FrameActionsDialog(
                index = i, canPaste = st.clip != null, canDelete = st.project.frameCount > 1,
                onPasteLeft = { st.edit { p -> p.insertFrameAt(i, st.clip ?: emptyMap()) }; dialog = null },
                onNewLeft = { st.edit { p -> p.insertFrameAt(i) }; dialog = null },
                onCopy = { st.clip = st.project.frameClip(i); dialog = null },
                onPng = { dialog = null; st.selectFrame(i); pngLauncher.launch("${baseName}_${i + 1}.png") },
                onDelete = { st.edit { p -> p.select(i).deleteCurrentFrame() }; dialog = null },
                onNewRight = { st.edit { p -> p.insertFrameAt(i + 1) }; dialog = null },
                onPasteRight = { st.edit { p -> p.insertFrameAt(i + 1, st.clip ?: emptyMap()) }; dialog = null },
                onDuplicate = { st.edit { p -> p.select(i).duplicateCurrentFrame() }; dialog = null },
                onSelectMany = {
                    st.frameSel = i..i
                    dialog = null
                    toast("Arraste sobre os frames desta camada para selecionar")
                },
                onDismiss = { dialog = null },
            )
        }
        is EditorDialog.BrushLibrary -> {
            val isBrush = d.tool == Tool.BRUSH
            BrushLibraryDialog(
                kind = st.kindOf(d.tool), selectedId = if (isBrush) st.brushPresetId else st.eraserPresetId,
                onSelect = { p -> st.applyPreset(p); dialog = null },
                onSettings = { p -> st.applyPreset(p); dialog = EditorDialog.BrushSettings(d.tool) },
                onDismiss = { dialog = null },
            )
        }
        is EditorDialog.BrushSettings -> {
            val isBrush = d.tool == Tool.BRUSH
            BrushSettingsDialog(
                kind = st.kindOf(d.tool),
                preset = BrushLibrary.byId(st.presetIdOf(d.tool)),
                size = if (isBrush) st.brushSize else st.eraserSize,
                opacity = if (isBrush) st.brushOpacity else st.eraserOpacity,
                stabilizer = st.stabilizer, smoothing = st.smoothing, mode = st.drawMode,
                onSize = { if (isBrush) st.brushSize = it else st.eraserSize = it },
                onOpacity = { if (isBrush) st.brushOpacity = it else st.eraserOpacity = it },
                onStabilizer = { st.stabilizer = it; prefs.stabilizer = it },
                onSmoothing = { st.smoothing = it; prefs.smoothing = it },
                onMode = { st.drawMode = it },
                onDismiss = { dialog = null },
            )
        }
        EditorDialog.BucketSettings -> BucketDialog(
            gap = st.bucketGap, grow = st.bucketGrow,
            onChange = { g, e -> st.bucketGap = g; st.bucketGrow = e; dialog = null },
            onDismiss = { dialog = null },
        )
        EditorDialog.Onion -> OnionDialog(
            on = st.onionOn, before = st.onionBefore, after = st.onionAfter,
            onChange = { on, b, a -> st.onionOn = on; st.onionBefore = b; st.onionAfter = a; dialog = null },
            onDismiss = { dialog = null },
        )
        EditorDialog.Grid -> GridDialog(
            type = st.gridType, cell = st.gridCell,
            onChange = { t, c -> st.gridType = t; st.gridCell = c; dialog = null },
            onDismiss = { dialog = null },
        )
        EditorDialog.Resolution -> ResolutionDialog(
            width = sheetW, height = sheetH,
            onApply = { w, h ->
                sheetW = w
                sheetH = h
                sel.clear()
                st.view = fitFree(w.toFloat(), h.toFloat())
                dialog = null
            },
            onDismiss = { dialog = null },
        )
        EditorDialog.Organize -> OrganizeDialog(
            timelineBottom = st.timelineBottom, toolsRight = st.toolsRight,
            onChange = { b, r ->
                st.timelineBottom = b; prefs.timelineBottom = b
                st.toolsRight = r; prefs.toolsRight = r
            },
            onDismiss = { dialog = null },
        )
        EditorDialog.FpsEdit -> {
            var text by remember { mutableStateOf(fps.toString()) }
            // Toque longo em Reproduzir (ou toque nos fps): FPS do projeto e modo de reprodução.
            StudioDialog("Reprodução", { dialog = null }, "OK", {
                val v = text.toIntOrNull()
                if (v != null && v in 1..120) { fps = v; dialog = null } else toast("Use um valor entre 1 e 120")
            }) {
                OutlinedTextField(
                    text, { text = it.filter { ch -> ch.isDigit() }.take(3) }, singleLine = true,
                    label = { Text("FPS (1–120)") }, keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Number),
                    modifier = Modifier.fillMaxWidth()
                )
                Row(Modifier.fillMaxWidth().padding(top = 8.dp), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    for ((label, m) in listOf("Uma vez" to PlayMode.ONCE, "Loop" to PlayMode.LOOP, "Ping-pong" to PlayMode.PING_PONG)) {
                        val picked = st.playMode == m
                        Box(
                            Modifier.weight(1f).clip(RoundedCornerShape(9.dp))
                                .background(if (picked) StudioColors.Accent else StudioColors.Surface2)
                                .clickable { st.playMode = m }.padding(vertical = 8.dp),
                            contentAlignment = Alignment.Center,
                        ) { Text(label, style = StudioType.Label.copy(fontSize = 11.sp)) }
                    }
                }
            }
        }
    }
}
