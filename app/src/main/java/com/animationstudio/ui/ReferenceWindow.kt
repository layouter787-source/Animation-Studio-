package com.animationstudio.ui

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.detectDragGestures
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.gestures.detectTransformGestures
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.drawscope.withTransform
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.IntSize
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlin.math.roundToInt

/**
 * Janela de referência flutuante. Mover: arraste a barra (alta, 40 dp) OU a própria imagem com um dedo. Redimensionar: arraste a alça
 * do canto (zona de toque de 56 dp, segue o dedo na diagonal). Zoom da imagem: pinça (até 8×); duplo toque repõe. Três níveis de
 * opacidade. Fica sempre dentro do ecrã (o limite aplica-se ao movimento, por isso nunca "prende" fora da área).
 */
@Composable
internal fun ReferenceWindow(
    image: ImageBitmap,
    offset: Offset,
    widthPx: Float,
    opacity: Float,
    container: IntSize,
    onMove: (Offset) -> Unit,
    onResize: (Float) -> Unit,
    onCycleOpacity: () -> Unit,
    onClose: () -> Unit,
) {
    val density = LocalDensity.current
    val aspect = image.height.toFloat() / image.width.toFloat()
    var zoom by remember { mutableFloatStateOf(1f) }
    var pan by remember { mutableStateOf(Offset.Zero) }
    val widthDp = with(density) { widthPx.toDp() }
    val heightDp = widthDp * aspect
    val curMove by rememberUpdatedState(onMove)
    val curOffset by rememberUpdatedState(offset)
    val curResize by rememberUpdatedState(onResize)
    val maxX = (container.width - widthPx).coerceAtLeast(0f)
    val maxY = (container.height - 60f).coerceAtLeast(0f)
    val curMax by rememberUpdatedState(Offset(maxX, maxY))
    // Mover: o deslocamento guardado nunca sai da área visível (se saísse, o dedo teria de "desfazer" o excesso antes da janela voltar a mexer).
    val moveBy: (Offset) -> Unit = { d ->
        val o = curOffset
        val m = curMax
        val nx = (o.x.coerceIn(0f, m.x) + d.x).coerceIn(0f, m.x)
        val ny = (o.y.coerceIn(0f, m.y) + d.y).coerceIn(0f, m.y)
        curMove(Offset(nx - o.x, ny - o.y))
    }

    Column(
        Modifier.offset { IntOffset(offset.x.coerceIn(0f, maxX).roundToInt(), offset.y.coerceIn(0f, maxY).roundToInt()) }
            .width(widthDp).graphicsLayer { alpha = opacity }.studioCard(12.dp),
    ) {
        Row(
            Modifier.fillMaxWidth().height(40.dp).background(StudioColors.Surface2)
                .pointerInput(Unit) { detectDragGestures { change, d -> change.consume(); moveBy(d) } },
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(6.dp),
        ) {
            Box(Modifier.padding(start = 4.dp)) { GripGlyph(StudioColors.InkDim, Modifier.size(16.dp)) }
            Text("REFERÊNCIA", style = StudioType.Caption.copy(fontSize = 9.sp), modifier = Modifier.weight(1f))
            Box(
                Modifier.clip(RoundedCornerShape(8.dp)).clickable(onClick = onCycleOpacity).padding(horizontal = 10.dp, vertical = 8.dp),
            ) { Text("${(opacity * 100).roundToInt()}%", style = StudioType.Number.copy(fontSize = 10.sp)) }
            Box(
                Modifier.size(width = 44.dp, height = 40.dp).clickable(onClick = onClose),
                contentAlignment = Alignment.Center,
            ) { Text("✕", style = StudioType.Label.copy(fontSize = 12.sp)) }
        }
        Box(
            Modifier.fillMaxWidth().height(heightDp).background(Color.White)
                .pointerInput(Unit) { detectTapGestures(onDoubleTap = { zoom = 1f; pan = Offset.Zero }) }
                .pointerInput(Unit) {
                    detectTransformGestures { _, p, z, _ ->
                        zoom = (zoom * z).coerceIn(1f, 8f)
                        if (zoom <= 1.001f) { pan = Offset.Zero; if (z == 1f) moveBy(p) } else pan += p
                    }
                },
        ) {
            Canvas(Modifier.fillMaxSize()) {
                val center = Offset(size.width / 2f, size.height / 2f)
                withTransform({ translate(pan.x, pan.y); scale(zoom, zoom, center) }) {
                    drawImage(image, dstSize = IntSize(size.width.roundToInt(), size.height.roundToInt()))
                }
            }
            Box(
                Modifier.align(Alignment.BottomEnd).size(56.dp)
                    .pointerInput(Unit) { detectDragGestures { change, d -> change.consume(); curResize((d.x + d.y / aspect) / 2f) } },
                contentAlignment = Alignment.BottomEnd,
            ) {
                Box(
                    Modifier.padding(8.dp).size(20.dp).clip(RoundedCornerShape(6.dp))
                        .background(StudioColors.Accent).border(1.dp, Color.White, RoundedCornerShape(4.dp))
                )
            }
        }
    }
}
