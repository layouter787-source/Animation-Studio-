package com.animationstudio.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.filled.GridOn
import androidx.compose.material.icons.filled.Transform
import androidx.compose.material3.Icon
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.animationstudio.domain.SelOp

/** Botão do painel da seleção: texto (e ícone opcional); cinzento quando não se pode usar. */
@Composable
private fun PanelButton(
    label: String,
    modifier: Modifier = Modifier,
    enabled: Boolean = true,
    selected: Boolean = false,
    icon: ImageVector? = null,
    onClick: () -> Unit,
) {
    val shape = RoundedCornerShape(9.dp)
    val tint = if (!enabled) StudioColors.InkDim.copy(alpha = 0.5f) else if (selected) Color.White else StudioColors.Ink
    Column(
        modifier.height(48.dp).clip(shape)
            .background(if (selected) StudioColors.Accent else StudioColors.Surface2)
            .border(1.dp, if (selected) StudioColors.Accent else StudioColors.Outline, shape)
            .clickable(enabled = enabled, onClick = onClick)
            .padding(horizontal = 3.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.Center,
    ) {
        if (icon != null) Icon(icon, label, tint = tint, modifier = Modifier.size(StudioDims.Icon))
        Text(label, style = StudioType.Label.copy(fontSize = 9.sp, color = tint), textAlign = TextAlign.Center, maxLines = 2)
    }
}

/**
 * Painel da ferramenta de seleção, simples: ao terminar a forma a seleção já é levantada e aparece a caixa de transformação
 * (mover, ampliar, rodar) com Perspetiva/Malha à mão; as operações avançadas (somar, subtrair, inverter, flip…) ficam atrás de "Mais". Ocupa o lugar da barra de ferramentas: ao tocar
 * no laço a barra fecha e este painel abre; tocar no ícone do laço, no topo, fecha o painel e volta à barra.
 *
 * Forma: laço, retângulo, elipse ou varinha mágica (toque numa cor; tolerância e contígua/global). Modo: nova, somar ou
 * subtrair da seleção que já existe. A seleção aparece como contorno; tocar dentro dela (ou em "Levantar") passa-a a
 * imagem flutuante, que se move, amplia, roda, copia ou deforma. Inverter, expandir, contrair e suavizar atuam na máscara.
 * A seleção fixa-se ao tocar fora dela, em "Selec. nada" ou ao mudar de ferramenta.
 */
@Composable
internal fun SelectionPanel(
    sel: SelectionState,
    hasFloating: Boolean,
    canPaste: Boolean,
    perspectiveOn: Boolean,
    busy: Boolean,
    onClose: () -> Unit,
    onSelectAll: () -> Unit,
    onSelectNone: () -> Unit,
    onLift: () -> Unit,
    onDeleteInside: () -> Unit,
    onInvert: () -> Unit,
    onGrow: () -> Unit,
    onShrink: () -> Unit,
    onSmooth: () -> Unit,
    onCopy: () -> Unit,
    onPaste: () -> Unit,
    onFlipH: () -> Unit,
    onFlipV: () -> Unit,
    onPerspective: () -> Unit,
    onMesh: () -> Unit,
) {
    val hasMask = sel.mask != null
    val gap = StudioDims.Gap
    var more by remember { mutableStateOf(false) }
    val hint = when {
        hasFloating -> "Arraste para mover. Cantos: ampliar. Ponto de cima: rodar."
        hasMask -> "Toque dentro da seleção para a mover."
        sel.mode == SelMode.WAND -> "Toque numa cor para a selecionar."
        sel.mode == SelMode.LASSO -> "Desenhe à volta do que quer mover."
        else -> "Arraste para marcar a área."
    }
    Column(
        Modifier.width(StudioDims.PanelWidth + 56.dp).padding(horizontal = 2.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
    ) {
        Column(
            Modifier.studioCard(12.dp).padding(StudioDims.Pad),
            horizontalAlignment = Alignment.CenterHorizontally,
            verticalArrangement = Arrangement.spacedBy(gap),
        ) {
            Box(
                Modifier.size(StudioDims.Cell).clip(RoundedCornerShape(9.dp)).background(StudioColors.Accent).clickable(onClick = onClose),
                contentAlignment = Alignment.Center,
            ) { LassoGlyph(Color.White, Modifier.size(22.dp)) }
            Text(hint, style = StudioType.Caption, textAlign = TextAlign.Center, modifier = Modifier.fillMaxWidth())
            if (hasFloating) {
                // Já com a caixa de transformação: perspetiva e malha são alternâncias da própria caixa.
                Row(horizontalArrangement = Arrangement.spacedBy(gap)) {
                    PanelButton("Perspetiva", Modifier.weight(1f), selected = perspectiveOn, icon = Icons.Default.Transform, onClick = onPerspective)
                    PanelButton("Malha", Modifier.weight(1f), enabled = !busy, icon = Icons.Default.GridOn, onClick = onMesh)
                }
                Row(horizontalArrangement = Arrangement.spacedBy(gap)) {
                    PanelButton("Copiar", Modifier.weight(1f), onClick = onCopy)
                    PanelButton("Fixar", Modifier.weight(1f), selected = true, onClick = onSelectNone)
                }
                PanelButton(if (more) "Menos ▴" else "Mais ▾", Modifier.fillMaxWidth(), onClick = { more = !more })
                if (more) {
                    Row(horizontalArrangement = Arrangement.spacedBy(gap)) {
                        PanelButton("Flip horizontal", Modifier.weight(1f), onClick = onFlipH)
                        PanelButton("Flip vertical", Modifier.weight(1f), onClick = onFlipV)
                    }
                }
            } else {
                // Forma: a única escolha antes de selecionar. Ao terminar o desenho da forma a seleção já vem com a caixa de transformação.
                Row(horizontalArrangement = Arrangement.spacedBy(gap)) {
                    PanelButton("Laço", Modifier.weight(1f), selected = sel.mode == SelMode.LASSO, onClick = { sel.mode = SelMode.LASSO })
                    PanelButton("Retângulo", Modifier.weight(1f), selected = sel.mode == SelMode.RECT, onClick = { sel.mode = SelMode.RECT })
                }
                Row(horizontalArrangement = Arrangement.spacedBy(gap)) {
                    PanelButton("Elipse", Modifier.weight(1f), selected = sel.mode == SelMode.ELLIPSE, onClick = { sel.mode = SelMode.ELLIPSE })
                    PanelButton("Varinha", Modifier.weight(1f), selected = sel.mode == SelMode.WAND, onClick = { sel.mode = SelMode.WAND })
                }
                if (sel.mode == SelMode.WAND) {
                    Row(horizontalArrangement = Arrangement.spacedBy(gap)) {
                        PanelButton(
                            "Tolerância ${sel.tol}", Modifier.weight(1f),
                            onClick = { sel.tol = when { sel.tol < 8 -> 8; sel.tol < 32 -> 32; sel.tol < 64 -> 64; sel.tol < 128 -> 128; else -> 0 } },
                        )
                        PanelButton(if (sel.contiguous) "Contígua" else "Global", Modifier.weight(1f), onClick = { sel.contiguous = !sel.contiguous })
                    }
                }
                if (hasMask) {
                    Row(horizontalArrangement = Arrangement.spacedBy(gap)) {
                        PanelButton("Mover", Modifier.weight(1f), enabled = !busy, onClick = onLift)
                        PanelButton("Apagar", Modifier.weight(1f), enabled = !busy, onClick = onDeleteInside)
                    }
                    PanelButton("Desselecionar", Modifier.fillMaxWidth(), onClick = onSelectNone)
                } else {
                    Row(horizontalArrangement = Arrangement.spacedBy(gap)) {
                        PanelButton("Selec. todos", Modifier.weight(1f), enabled = !busy, onClick = onSelectAll)
                        if (canPaste) PanelButton("Colar", Modifier.weight(1f), onClick = onPaste)
                        else PanelButton("Malha", Modifier.weight(1f), enabled = !busy, icon = Icons.Default.GridOn, onClick = onMesh)
                    }
                }
                PanelButton(if (more) "Menos ▴" else "Mais ▾", Modifier.fillMaxWidth(), onClick = { more = !more })
                if (more) {
                    // Somar/Subtrair: com eles a seleção não levanta sozinha, para se poder juntar mais áreas antes de "Mover".
                    Row(horizontalArrangement = Arrangement.spacedBy(gap)) {
                        PanelButton("Nova", Modifier.weight(1f), selected = sel.op == SelOp.REPLACE, onClick = { sel.op = SelOp.REPLACE })
                        PanelButton("Somar", Modifier.weight(1f), selected = sel.op == SelOp.ADD, onClick = { sel.op = SelOp.ADD })
                        PanelButton("Subtrair", Modifier.weight(1f), selected = sel.op == SelOp.SUBTRACT, onClick = { sel.op = SelOp.SUBTRACT })
                    }
                    if (hasMask) {
                        Row(horizontalArrangement = Arrangement.spacedBy(gap)) {
                            PanelButton("Inverter", Modifier.weight(1f), enabled = !busy, onClick = onInvert)
                            PanelButton("Suavizar", Modifier.weight(1f), enabled = !busy, onClick = onSmooth)
                        }
                        Row(horizontalArrangement = Arrangement.spacedBy(gap)) {
                            PanelButton("Expandir", Modifier.weight(1f), enabled = !busy, onClick = onGrow)
                            PanelButton("Contrair", Modifier.weight(1f), enabled = !busy, onClick = onShrink)
                        }
                    }
                }
            }
        }
    }
}
