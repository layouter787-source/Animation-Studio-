package com.animationstudio.ui

import androidx.compose.ui.unit.dp

/** Medidas únicas do estúdio: todos os botões das barras têm o mesmo tamanho, espaçamento e margem. */
internal object StudioDims {
    val Cell = 30.dp
    val Gap = 3.dp
    val Pad = 3.dp
    val Icon = 15.dp
    /** Altura de cada linha da timeline (frames e nomes das camadas): um pouco maior que os botões, para os frames se verem melhor. */
    val TimelineCell = 38.dp
    /** Largura de cada botão do painel de ferramentas (a altura continua a ser [Cell]). */
    val PanelCell = 38.dp
    /** Largura de um painel de duas colunas: 2 botões + espaço + margem do cartão. */
    val PanelWidth = PanelCell * 2 + Gap + Pad * 2 + 6.dp
}
