package com.animationstudio.ui

import androidx.compose.animation.core.Animatable
import androidx.compose.animation.core.LinearEasing
import androidx.compose.animation.core.tween
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.gestures.detectDragGestures
import androidx.compose.foundation.gestures.detectDragGesturesAfterLongPress
import androidx.compose.foundation.gestures.detectHorizontalDragGestures
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.gestures.detectVerticalDragGestures
import androidx.compose.foundation.gestures.scrollBy
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.Add
import androidx.compose.material.icons.filled.Brush
import androidx.compose.material.icons.filled.FitScreen
import androidx.compose.material.icons.filled.Image
import androidx.compose.material.icons.filled.MoreVert
import androidx.compose.material.icons.filled.Movie
import androidx.compose.material.icons.filled.Pause
import androidx.compose.material.icons.filled.PlayArrow
import androidx.compose.material.icons.filled.Redo
import androidx.compose.material.icons.filled.Undo
import androidx.compose.material.icons.filled.Videocam
import androidx.compose.material3.Icon
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableLongStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.clipToBounds
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.draw.rotate
import androidx.compose.ui.draw.shadow
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Rect
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.drawscope.withTransform
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.hapticfeedback.HapticFeedbackType
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.layout.onGloballyPositioned
import androidx.compose.ui.layout.onSizeChanged
import androidx.compose.ui.layout.positionInRoot
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalHapticFeedback
import androidx.compose.ui.text.style.TextDecoration
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.animationstudio.domain.Layer
import com.animationstudio.domain.Project
import com.animationstudio.domain.extendHold
import com.animationstudio.domain.frameClip
import com.animationstudio.domain.holdEnd
import com.animationstudio.domain.insertFrameAt
import com.animationstudio.domain.layerClip
import com.animationstudio.domain.pasteLayerClip
import com.animationstudio.domain.shrinkHold
import kotlin.math.floor
import kotlin.math.roundToInt
import kotlinx.coroutines.delay

/** Barra flutuante do estúdio: fundo azul escuro, contorno com brilho azul e cantos arredondados. */
internal fun Modifier.studioGlow(radius: Dp = 14.dp): Modifier {
    val shape = RoundedCornerShape(radius)
    return this.shadow(8.dp, shape, ambientColor = StudioColors.Accent, spotColor = StudioColors.Accent)
        .clip(shape).background(StudioColors.Navy)
        .border(
            1.dp,
            androidx.compose.ui.graphics.Brush.verticalGradient(listOf(StudioColors.Accent.copy(alpha = 0.6f), StudioColors.Outline)),
            shape,
        )
}

/** Cartão do estúdio: superfície azul escura com contorno fino e cantos arredondados. */
internal fun Modifier.studioCard(radius: Dp = 14.dp): Modifier {
    val shape = RoundedCornerShape(radius)
    return this.clip(shape).background(StudioColors.Surface).border(1.dp, StudioColors.Outline, shape)
}

/** Estende ([steps] > 0) ou encurta ([steps] < 0) a duração do frame atual. */
private fun EditorState.holdSteps(steps: Int) {
    if (playing || steps == 0) return
    edit { p -> if (steps > 0) p.extendHold(p.currentFrame, steps) else p.shrinkHold(p.currentFrame, -steps) }
}

@Composable
internal fun ToolCell(
    modifier: Modifier = Modifier,
    width: Dp = StudioDims.Cell,
    height: Dp = StudioDims.Cell,
    selected: Boolean = false,
    enabled: Boolean = true,
    onLongClick: (() -> Unit)? = null,
    onDoubleClick: (() -> Unit)? = null,
    onClick: () -> Unit,
    content: @Composable (Color) -> Unit,
) {
    val tint = if (selected) Color.White else if (enabled) StudioColors.Ink else StudioColors.InkDim.copy(alpha = 0.5f)
    val shape = RoundedCornerShape(8.dp)
    Box(
        modifier.size(width = width, height = height).clip(shape)
            .background(if (selected) StudioColors.Accent else StudioColors.Surface2)
            .border(1.dp, if (selected) StudioColors.Accent else StudioColors.Outline, shape)
            .combinedClickable(onClick = onClick, onLongClick = onLongClick, onDoubleClick = onDoubleClick),
        contentAlignment = Alignment.Center,
    ) { content(tint) }
}

// ---------------------------------------------------------------------------------------------
// Interface de telemóvel. Barra da timeline (esquerda para a direita):
//   menu e ⋮ | nomes das camadas | frames (a barra estica com eles) | câmara e ajustar / Studio e referência
// ---------------------------------------------------------------------------------------------

private val NameW = 92.dp
private val FrameW = 38.dp

@Composable
internal fun TopBar(
    st: EditorState,
    sw: Int,
    sh: Int,
    expanded: Boolean,
    onMenu: () -> Unit,
    onLayerMenu: () -> Unit,
    onCamera: () -> Unit,
    onFit: () -> Unit,
    onStudio: () -> Unit,
    onReference: () -> Unit,
    onReferenceLong: () -> Unit,
    refActive: Boolean,
    onLayerOptions: (Layer) -> Unit,
    onMoveLayer: (Long, Int) -> Unit,
    onFrameOptions: (Int) -> Unit,
    modifier: Modifier = Modifier,
    cameraActive: Boolean = false,
    cameraKeys: Set<Long> = emptySet(),
) {
    val gap = StudioDims.Gap
    Row(
        modifier.studioGlow(14.dp).padding(4.dp),
        horizontalArrangement = Arrangement.spacedBy(gap),
        verticalAlignment = Alignment.Top,
    ) {
        // Esquerda: menu principal e, por baixo, camada, cenário e onion (⋮).
        Column(verticalArrangement = Arrangement.spacedBy(gap)) {
            ToolCell(onClick = onMenu) { MenuGlyph(it, Modifier.size(StudioDims.Icon)) }
            ToolCell(onClick = onLayerMenu) { Icon(Icons.Default.MoreVert, "Camada, cenário e onion", tint = it, modifier = Modifier.size(StudioDims.Icon)) }
        }
        TopBarLayers(st, sw, sh, expanded, onLayerOptions, onMoveLayer, onFrameOptions, cameraKeys, Modifier.weight(1f, fill = false))
        Column(verticalArrangement = Arrangement.spacedBy(gap)) {
            Row(horizontalArrangement = Arrangement.spacedBy(gap)) {
                ToolCell(selected = cameraActive, onClick = onCamera) { Icon(Icons.Default.Videocam, "Câmara", tint = it, modifier = Modifier.size(StudioDims.Icon)) }
                ToolCell(onClick = onFit) { Icon(Icons.Default.FitScreen, "Ajustar à folha", tint = it, modifier = Modifier.size(StudioDims.Icon)) }
            }
            Row(horizontalArrangement = Arrangement.spacedBy(gap)) {
                ToolCell(onClick = onStudio) { Icon(Icons.Default.Movie, "Studio", tint = it, modifier = Modifier.size(StudioDims.Icon)) }
                ToolCell(selected = refActive, onLongClick = onReferenceLong, onClick = onReference) {
                    Icon(Icons.Default.Image, "Imagem de referência", tint = it, modifier = Modifier.size(StudioDims.Icon))
                }
            }
        }
    }
}

/** Move o frame [from] para a posição [to] (índice final) em todas as camadas: copia o conteúdo, apaga e volta a inserir. */
private fun Project.moveFrame(from: Int, to: Int): Project {
    if (from == to || frameCount < 2) return this
    val clip = frameClip(from)
    val without = select(from).deleteCurrentFrame()
    return without.insertFrameAt(to.coerceIn(0, without.frameCount), clip)
}

@Composable
private fun TopBarLayers(
    st: EditorState,
    sw: Int,
    sh: Int,
    expanded: Boolean,
    onLayerOptions: (Layer) -> Unit,
    onMoveLayer: (Long, Int) -> Unit,
    onFrameOptions: (Int) -> Unit,
    cameraKeys: Set<Long>,
    modifier: Modifier,
) {
    val all = st.project.layers.asReversed()
    val rows = if (expanded) all else all.take(2)
    val cellH = StudioDims.TimelineCell
    val gap = StudioDims.Gap
    val rowH = cellH + gap
    val rowPx = with(LocalDensity.current) { rowH.toPx() }
    val curMove by rememberUpdatedState(onMoveLayer)
    val hScroll = rememberScrollState()
    val vScroll = rememberScrollState()
    val curFrame = st.project.currentFrame
    val frameCount = st.project.frameCount
    val step = FrameW + 3.dp
    val stepPx = with(LocalDensity.current) { step.toPx() }
    val haptic = LocalHapticFeedback.current
    var viewport by remember { mutableIntStateOf(0) }
    // Mover frames: segurar levanta o frame, arrastar mostra onde cai (marca vermelha), soltar move.
    var dragFrom by remember { mutableIntStateOf(-1) }
    var dragRow by remember { mutableIntStateOf(0) }
    var fingerView by remember { mutableFloatStateOf(0f) }   // posição do dedo na janela da timeline (não no conteúdo)
    // Seleção de vários frames (modo ligado em st.frameSel): arrastar sobre os frames seleciona e copia; arrastar a faixa cola.
    var selAnchor by remember { mutableIntStateOf(-1) }
    var selDragging by remember { mutableStateOf(false) }
    var blockDrag by remember { mutableStateOf(false) }
    var blockGrab by remember { mutableFloatStateOf(0f) }    // onde, dentro da faixa, o dedo pegou (px)
    // Cursor de reprodução: posição em frames (inteiro + fração). Parado fica no meio do frame atual.
    var playPos by remember { mutableFloatStateOf(curFrame + 0.5f) }
    var lastT by remember { mutableLongStateOf(0L) }
    var period by remember { mutableIntStateOf(83) }
    LaunchedEffect(curFrame, frameCount, viewport, st.playing) {
        if (st.playing) return@LaunchedEffect
        playPos = curFrame + 0.5f
        val left = curFrame * stepPx
        val right = left + stepPx
        val v = hScroll.value
        if (left < v) hScroll.animateScrollTo(left.toInt().coerceAtLeast(0))
        else if (viewport > 0 && right > v + viewport) hScroll.animateScrollTo((right - viewport).toInt().coerceAtLeast(0))
    }
    // A reproduzir: o cursor fica parado a ~30% da janela e a fita de frames desliza por baixo, ao ritmo real dos frames.
    LaunchedEffect(st.playing, curFrame) {
        if (!st.playing) { lastT = 0L; return@LaunchedEffect }
        val now = System.nanoTime()
        if (lastT != 0L) period = ((now - lastT) / 1_000_000L).toInt().coerceIn(16, 2000)
        lastT = now
        val anchor = viewport * 0.3f
        val anim = Animatable(curFrame.toFloat())
        anim.animateTo((curFrame + 1).toFloat(), tween(period, easing = LinearEasing)) {
            playPos = value
            val want = (value * stepPx - anchor).coerceIn(0f, hScroll.maxValue.toFloat())
            hScroll.dispatchRawDelta(want - hScroll.value)
        }
    }
    // Perto das bordas, a timeline desliza sozinha enquanto se arrasta um frame.
    LaunchedEffect(dragFrom, selDragging) {
        if (dragFrom < 0 && !selDragging) return@LaunchedEffect
        val edge = stepPx * 0.9f
        while (true) {
            val x = fingerView
            val d = if (x < edge) -16f else if (viewport > 0 && x > viewport - edge) 16f else 0f
            if (d != 0f) hScroll.scrollBy(d)
            delay(16)
        }
    }
    val padPx = with(LocalDensity.current) { 1.5.dp.toPx() }
    val onLift: (Int, Int, Float) -> Unit = { i, row, contentX ->
        if (!st.playing) {
            dragFrom = i
            dragRow = row
            fingerView = contentX - hScroll.value
            haptic.performHapticFeedback(HapticFeedbackType.LongPress)
        }
    }
    val onDragTo: (Float) -> Unit = { contentX -> fingerView = contentX - hScroll.value }
    val onDrop: () -> Unit = {
        val from = dragFrom
        val target = floor((fingerView + hScroll.value) / stepPx).toInt().coerceIn(0, (frameCount - 1).coerceAtLeast(0))
        dragFrom = -1
        if (from >= 0 && target != from) st.edit { p -> p.moveFrame(from, target) }
    }
    val onCancel: () -> Unit = { dragFrom = -1 }
    val onSelStart: (Int, Int, Float) -> Unit = { i, row, contentX ->
        val range = st.frameSel
        if (!st.playing && range != null && rows.getOrNull(row)?.id == st.frameSelLayer) {
            fingerView = contentX - hScroll.value
            haptic.performHapticFeedback(HapticFeedbackType.LongPress)
            if (i in range) {
                blockDrag = true
                blockGrab = contentX - range.first * stepPx
                dragFrom = range.first
                dragRow = row
            } else {
                selAnchor = i
                selDragging = true
                st.frameSel = i..i
            }
        }
    }
    val onSelMove: (Float) -> Unit = { contentX ->
        fingerView = contentX - hScroll.value
        if (selDragging) {
            val j = floor((fingerView + hScroll.value) / stepPx).toInt().coerceIn(0, (frameCount - 1).coerceAtLeast(0))
            st.frameSel = minOf(selAnchor, j)..maxOf(selAnchor, j)
        }
    }
    val onSelEnd: () -> Unit = {
        if (blockDrag) {
            // O primeiro frame da cópia cai no frame sob a ponta esquerda da faixa; passar do fim estende a timeline.
            val target = ((fingerView + hScroll.value - blockGrab) / stepPx).roundToInt().coerceAtLeast(0)
            blockDrag = false
            dragFrom = -1
            val range = st.frameSel
            if (range != null) {
                val layer = st.frameSelLayer
                val clip = st.project.layerClip(layer, range)
                st.edit { p -> p.pasteLayerClip(layer, target, clip) }
                st.frameSel = null
            }
        } else if (selDragging) {
            selDragging = false
        }
    }
    val onSelCancel: () -> Unit = { blockDrag = false; selDragging = false; dragFrom = -1 }
    Row(
        modifier.heightIn(max = rowH * 5).verticalScroll(vScroll),
        horizontalArrangement = Arrangement.spacedBy(gap),
    ) {
        Column(Modifier.width(NameW), verticalArrangement = Arrangement.spacedBy(gap)) {
            for (l in rows) {
                val isActive = l.id == st.activeLayerId
                val shape = RoundedCornerShape(8.dp)
                Row(
                    Modifier.height(cellH).fillMaxWidth().clip(shape)
                        .background(if (isActive) StudioColors.AccentSoft else StudioColors.Surface2)
                        .border(1.dp, if (isActive) StudioColors.Accent else StudioColors.Outline, shape)
                        .pointerInput(l.id) {
                            var acc = 0f
                            detectVerticalDragGestures(onDragStart = { acc = 0f }) { change, dy ->
                                change.consume()
                                acc += dy
                                if (acc > rowPx) { curMove(l.id, -1); acc = 0f } else if (acc < -rowPx) { curMove(l.id, 1); acc = 0f }
                            }
                        }
                        .clickable { if (isActive) onLayerOptions(l) else st.activeLayerId = l.id }
                        .padding(horizontal = 8.dp),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    Text(
                        l.name, style = StudioType.Label.copy(fontSize = 11.sp), maxLines = 1, overflow = TextOverflow.Ellipsis,
                        textDecoration = if (l.visible) TextDecoration.None else TextDecoration.LineThrough,
                    )
                }
            }
        }
        Box(Modifier.weight(1f, fill = false).clipToBounds().onSizeChanged { viewport = it.width }) {
            Box(Modifier.horizontalScroll(hScroll)) {
                Column(verticalArrangement = Arrangement.spacedBy(gap)) {
                    rows.forEachIndexed { idx, l ->
                        FrameRow(st, l, idx, sw, sh, cellH, cameraKeys, onFrameOptions, dragFrom, dragRow, padPx, onLift, onDragTo, onDrop, onCancel, onSelStart, onSelMove, onSelEnd, onSelCancel)
                    }
                }
                if (!st.playing && dragFrom < 0 && st.frameSel == null) {
                    val proj = st.project
                    val endIdx = proj.holdEnd(proj.currentFrame)
                    val activeRow = rows.indexOfFirst { it.id == st.activeLayerId }.coerceAtLeast(0)
                    Box(
                        Modifier.offset(x = step * (endIdx + 1) - 10.dp, y = rowH * activeRow)
                            .size(width = 8.dp, height = cellH).clip(RoundedCornerShape(4.dp)).background(StudioColors.Accent)
                            .pointerInput(stepPx) {
                                var acc = 0f
                                detectHorizontalDragGestures(onDragStart = { acc = 0f }) { change, dx ->
                                    change.consume()
                                    acc += dx
                                    while (acc >= stepPx) { st.holdSteps(1); acc -= stepPx }
                                    while (acc <= -stepPx) { st.holdSteps(-1); acc += stepPx }
                                }
                            },
                        contentAlignment = Alignment.Center,
                    ) {
                        Box(Modifier.size(width = 2.dp, height = cellH * 0.45f).background(Color.White.copy(alpha = 0.9f)))
                    }
                }
                if (blockDrag && dragFrom >= 0) {
                    // Faixa de frames a ser movida para colar: moldura vermelha onde a cópia cai, e a faixa a seguir o dedo.
                    val contentX = fingerView + hScroll.value
                    val n = st.frameSel?.count() ?: 1
                    val target = ((contentX - blockGrab) / stepPx).roundToInt().coerceAtLeast(0)
                    val selRow = rows.indexOfFirst { it.id == st.frameSelLayer }.coerceAtLeast(0)
                    val shape = RoundedCornerShape(8.dp)
                    val blockW = step * n - 3.dp
                    // Moldura vermelha: onde a cópia vai cair, só na camada selecionada.
                    Box(
                        Modifier.offset(x = step * target + 1.5.dp, y = rowH * selRow).size(width = blockW, height = cellH)
                            .clip(shape).border(3.dp, Color(0xFF9B4458), shape),
                    )
                    Box(
                        Modifier.offset { IntOffset((contentX - blockGrab + padPx).roundToInt(), ((rowH * selRow).toPx() - 5.dp.toPx()).roundToInt()) }
                            .graphicsLayer { alpha = 0.9f }
                            .shadow(10.dp, shape).size(width = blockW, height = cellH).clip(shape)
                            .background(StudioColors.Accent.copy(alpha = 0.45f)).border(2.dp, StudioColors.Accent, shape),
                    )
                } else if (dragFrom >= 0) {
                    val contentX = fingerView + hScroll.value
                    val target = floor(contentX / stepPx).toInt().coerceIn(0, (frameCount - 1).coerceAtLeast(0))
                    val shape = RoundedCornerShape(8.dp)
                    // Marca vermelha: onde o frame vai cair.
                    Box(
                        Modifier.offset(x = step * target + 1.5.dp, y = rowH * dragRow).size(width = FrameW, height = cellH)
                            .clip(shape).background(Color(0xFF9B4458)),
                    )
                    // O frame levantado, a seguir o dedo.
                    Box(
                        Modifier.offset { IntOffset((contentX - stepPx / 2f + padPx).roundToInt(), ((rowH * dragRow).toPx() - 5.dp.toPx()).roundToInt()) }
                            .graphicsLayer { scaleX = 1.1f; scaleY = 1.1f }
                            .shadow(10.dp, shape).size(width = FrameW, height = cellH).clip(shape).background(Color.White)
                            .border(2.dp, StudioColors.Accent, shape),
                        contentAlignment = Alignment.Center,
                    ) {}
                }
            }
        }
    }
}

@Composable
private fun FrameRow(
    st: EditorState,
    l: Layer,
    rowIndex: Int,
    sw: Int,
    sh: Int,
    cellH: Dp,
    cameraKeys: Set<Long>,
    onFrameOptions: (Int) -> Unit,
    dragFrom: Int,
    dragRow: Int,
    padPx: Float,
    onLift: (Int, Int, Float) -> Unit,
    onDragTo: (Float) -> Unit,
    onDrop: () -> Unit,
    onCancel: () -> Unit,
    onSelStart: (Int, Int, Float) -> Unit,
    onSelMove: (Float) -> Unit,
    onSelEnd: () -> Unit,
    onSelCancel: () -> Unit,
) {
    val stepPx = with(LocalDensity.current) { (FrameW + 3.dp).toPx() }
    val sel = st.frameSel
    Row(Modifier.height(cellH), verticalAlignment = Alignment.CenterVertically) {
        st.project.frameIds.forEachIndexed { i, fid ->
            val strokes = l.drawingAt(fid)?.strokes
            val isCurrent = i == st.project.currentFrame
            val lifted = dragFrom >= 0 && sel == null && dragFrom == i && dragRow == rowIndex
            val picked = sel != null && l.id == st.frameSelLayer && i in sel
            val shape = RoundedCornerShape(8.dp)
            Box(
                Modifier.padding(horizontal = 1.5.dp).size(width = FrameW, height = cellH).clip(shape)
                    .graphicsLayer { alpha = if (lifted) 0.3f else 1f }
                    .background(if (strokes != null) Color.White else StudioColors.Surface2)
                    .border(if (picked || isCurrent) 2.dp else 1.dp, if (picked || isCurrent) StudioColors.Accent else StudioColors.Outline, shape)
                    .then(
                        if (sel == null) {
                            Modifier.pointerInput(i, l.id, isCurrent) {
                                detectTapGestures(onTap = {
                                    if (isCurrent) {
                                        st.activeLayerId = l.id
                                        onFrameOptions(i)
                                    } else {
                                        st.activeLayerId = l.id
                                        st.selectFrame(i)
                                    }
                                })
                            }.pointerInput(i, l.id) {
                                detectDragGesturesAfterLongPress(
                                    onDragStart = { o -> onLift(i, rowIndex, i * stepPx + padPx + o.x) },
                                    onDrag = { change, _ -> change.consume(); onDragTo(i * stepPx + padPx + change.position.x) },
                                    onDragEnd = { onDrop() },
                                    onDragCancel = { onCancel() },
                                )
                            }
                        } else {
                            // Modo "vários frames": tocar fora da faixa sai do modo; arrastar seleciona (ou, em cima da faixa, move-a para colar).
                            Modifier.pointerInput(i, l.id, true) {
                                detectTapGestures(onTap = {
                                    val r = st.frameSel
                                    if (r == null || l.id != st.frameSelLayer || i !in r) {
                                        st.frameSel = null
                                        st.activeLayerId = l.id
                                        st.selectFrame(i)
                                    }
                                })
                            }.then(
                                if (l.id == st.frameSelLayer) {
                                    Modifier.pointerInput(i, l.id, true) {
                                        detectDragGestures(
                                            onDragStart = { o -> onSelStart(i, rowIndex, i * stepPx + padPx + o.x) },
                                            onDrag = { change, _ -> change.consume(); onSelMove(i * stepPx + padPx + change.position.x) },
                                            onDragEnd = { onSelEnd() },
                                            onDragCancel = { onSelCancel() },
                                        )
                                    }
                                } else Modifier,
                            )
                        },
                    ),
            ) {
                if (picked) Box(Modifier.fillMaxSize().background(StudioColors.Accent.copy(alpha = 0.28f)))
                if (strokes != null) {
                    Canvas(Modifier.fillMaxSize()) { drawThumbnail(strokes, sw.toFloat(), sh.toFloat()) }
                }
                if (fid in cameraKeys) {
                    Box(
                        Modifier.align(Alignment.BottomStart).padding(start = 4.dp, bottom = 3.dp)
                            .size(5.dp).rotate(45f).background(StudioColors.Amber)
                    )
                }
            }
        }
    }
}

/** Menu do ⋮: adicionar camada, adicionar cenário, configurar onion (e duplicar a camada ativa). */
@Composable
internal fun LayerMenuDialog(
    onLayer: () -> Unit,
    onScenery: () -> Unit,
    onDuplicate: () -> Unit,
    onOnion: () -> Unit,
    onDismiss: () -> Unit,
) {
    StudioDialog("Camadas", onDismiss) {
        LayerMenuLine("Adicionar camada", onLayer)
        LayerMenuLine("Adicionar cenário", onScenery)
        LayerMenuLine("Duplicar a camada ativa", onDuplicate)
        LayerMenuLine("Configurar onion", onOnion)
    }
}

@Composable
private fun LayerMenuLine(text: String, onClick: () -> Unit) {
    Row(
        Modifier.fillMaxWidth().clickable(onClick = onClick).padding(vertical = 11.dp, horizontal = 4.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) { Text(text, style = StudioType.Body.copy(fontSize = 13.sp)) }
}

/**
 * Pega da timeline: uma aba pequena colada à barra (sem folga), com o lado da barra reto e os outros cantos redondos.
 * Tocar ou arrastar abre/fecha a lista completa de camadas.
 */
@Composable
internal fun ExpandTab(
    expanded: Boolean,
    atBottom: Boolean,
    onSet: (Boolean) -> Unit,
    modifier: Modifier = Modifier,
) {
    val curExpanded by rememberUpdatedState(expanded)
    val curSet by rememberUpdatedState(onSet)
    val r = 8.dp
    val shape = if (atBottom) RoundedCornerShape(topStart = r, topEnd = r) else RoundedCornerShape(bottomStart = r, bottomEnd = r)
    val line = StudioColors.Outline
    Box(
        modifier.size(width = 50.dp, height = 14.dp).clip(shape).background(StudioColors.Navy)
            .drawBehind {
                val rp = r.toPx()
                val w = size.width
                val h = size.height
                val p = Path()
                p.moveTo(0f, h)
                p.lineTo(0f, rp)
                p.arcTo(Rect(0f, 0f, 2 * rp, 2 * rp), 180f, 90f, false)
                p.lineTo(w - rp, 0f)
                p.arcTo(Rect(w - 2 * rp, 0f, w, 2 * rp), 270f, 90f, false)
                p.lineTo(w, h)
                withTransform({ if (!atBottom) scale(1f, -1f, Offset(w / 2f, h / 2f)) }) {
                    drawPath(p, line, style = Stroke(1.dp.toPx()))
                }
            }
            .pointerInput(atBottom) {
                detectVerticalDragGestures { change, dy ->
                    change.consume()
                    val expand = if (atBottom) dy < -3f else dy > 3f
                    val collapse = if (atBottom) dy > 3f else dy < -3f
                    if (expand) curSet(true) else if (collapse) curSet(false)
                }
            }
            .clickable { curSet(!curExpanded) },
        contentAlignment = Alignment.Center,
    ) {
        Box(Modifier.size(width = 20.dp, height = 3.dp).clip(RoundedCornerShape(2.dp)).background(Color(0xFF6E96FF)))
    }
}

/** Amostra de cor (círculo): toque abre a roda de cores; arrastar para a folha pinta a região onde se solta. */
@Composable
private fun ColorSwatch(
    st: EditorState,
    onColor: (ColorMethod) -> Unit,
    onSwatchDrag: (Offset) -> Unit,
    onSwatchDrop: (Offset) -> Unit,
    onSwatchCancel: () -> Unit,
) {
    val curSwDrag by rememberUpdatedState(onSwatchDrag)
    val curSwDrop by rememberUpdatedState(onSwatchDrop)
    val curSwCancel by rememberUpdatedState(onSwatchCancel)
    var swatchRoot by remember { mutableStateOf(Offset.Zero) }
    CheckerBox(
        Color(st.colorArgb),
        Modifier.size(StudioDims.Cell).clip(CircleShape)
            .border(2.dp, StudioColors.Ink, CircleShape)
            .onGloballyPositioned { swatchRoot = it.positionInRoot() }
            .pointerInput(Unit) {
                var cur = Offset.Zero
                detectDragGestures(
                    onDragStart = { o -> cur = swatchRoot + o; curSwDrag(cur) },
                    onDragEnd = { curSwDrop(cur) },
                    onDragCancel = { curSwCancel() },
                ) { change, d ->
                    change.consume()
                    cur += d
                    curSwDrag(cur)
                }
            }
            .clickable { onColor(ColorMethod.DISC) }
    )
}

@Composable
internal fun ToolPanel(
    st: EditorState,
    onToolTap: (Tool) -> Unit,
    onToolLibrary: (Tool) -> Unit,
    onToolSettings: (Tool) -> Unit,
    onAddFrame: () -> Unit,
    onPlayLong: () -> Unit,
    onColor: (ColorMethod) -> Unit,
    onSwatchDrag: (Offset) -> Unit,
    onSwatchDrop: (Offset) -> Unit,
    onSwatchCancel: () -> Unit,
) {
    val gap = StudioDims.Gap
    Column(Modifier.padding(6.dp)) {
        Column(
            Modifier.studioGlow(14.dp).padding(4.dp),
            verticalArrangement = Arrangement.spacedBy(gap),
        ) {
            Box(Modifier.size(width = StudioDims.PanelCell * 2 + gap, height = StudioDims.Cell), contentAlignment = Alignment.Center) {
                ColorSwatch(st, onColor, onSwatchDrag, onSwatchDrop, onSwatchCancel)
            }
            Row(horizontalArrangement = Arrangement.spacedBy(gap)) {
                ToolCell(
                    width = StudioDims.PanelCell, selected = st.tool == Tool.BRUSH, onLongClick = { onToolLibrary(Tool.BRUSH) },
                    onDoubleClick = { onToolSettings(Tool.BRUSH) }, onClick = { onToolTap(Tool.BRUSH) },
                ) { Icon(Icons.Default.Brush, "Pincel", tint = it, modifier = Modifier.size(StudioDims.Icon)) }
                ToolCell(
                    width = StudioDims.PanelCell, selected = st.tool == Tool.ERASER, onLongClick = { onToolLibrary(Tool.ERASER) },
                    onDoubleClick = { onToolSettings(Tool.ERASER) }, onClick = { onToolTap(Tool.ERASER) },
                ) { EraserGlyph(it, Modifier.size(StudioDims.Icon)) }
            }
            Row(horizontalArrangement = Arrangement.spacedBy(gap)) {
                ToolCell(width = StudioDims.PanelCell, selected = st.tool == Tool.LASSO, onClick = { onToolTap(Tool.LASSO) }) { LassoGlyph(it, Modifier.size(StudioDims.Icon)) }
                ToolCell(width = StudioDims.PanelCell, onClick = onAddFrame) { Icon(Icons.Default.Add, "Novo frame", tint = it, modifier = Modifier.size(StudioDims.Icon)) }
            }
            Row(horizontalArrangement = Arrangement.spacedBy(gap)) {
                ToolCell(width = StudioDims.PanelCell, enabled = st.history.canUndo && !st.playing, onClick = { st.undo() }) { Icon(Icons.Default.Undo, "Desfazer", tint = it, modifier = Modifier.size(StudioDims.Icon)) }
                ToolCell(width = StudioDims.PanelCell, enabled = st.history.canRedo && !st.playing, onClick = { st.redo() }) { Icon(Icons.Default.Redo, "Refazer", tint = it, modifier = Modifier.size(StudioDims.Icon)) }
            }
            ToolCell(width = StudioDims.PanelCell * 2 + gap, selected = st.playing, onLongClick = onPlayLong, onClick = { st.togglePlay() }) {
                Icon(if (st.playing) Icons.Default.Pause else Icons.Default.PlayArrow, if (st.playing) "Parar" else "Reproduzir", tint = it, modifier = Modifier.size(StudioDims.Icon))
            }
            Row(horizontalArrangement = Arrangement.spacedBy(gap)) {
                ToolCell(width = StudioDims.PanelCell, enabled = st.project.currentFrame > 0 && !st.playing, onClick = { st.go(-1) }) { TriangleGlyph(it, true, Modifier.size(StudioDims.Icon)) }
                ToolCell(width = StudioDims.PanelCell, enabled = st.project.currentFrame < st.project.frameCount - 1 && !st.playing, onClick = { st.go(1) }) { TriangleGlyph(it, false, Modifier.size(StudioDims.Icon)) }
            }
        }
    }
}
