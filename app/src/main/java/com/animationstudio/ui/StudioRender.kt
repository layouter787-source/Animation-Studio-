package com.animationstudio.ui

import android.os.Handler
import android.os.Looper
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.setValue
import com.animationstudio.domain.ViewTransform

/**
 * Opções globais de desenho (guardadas em [Prefs]).
 *  - [taperEnds]: pontas afinadas nos traços. Ligado por defeito: pontas finas que dependem da velocidade (ver InkOutline). Desligado: espessura uniforme e pontas redondas.
 *  - [pixelated]: desliga o anti-aliasing (traço com píxeis visíveis). DESLIGADO por defeito: traço limpo, sem
 *    pixelização nem desfoque. O utilizador pode ligar nas definições do pincel.
 *  - [inkPercent]: (já não usado pelo balde) o balde conta qualquer vestígio de tinta como parede, para não vazar por linhas finas.
 *  - [view]: vista atual do editor (zoom, rotação, posição). O desenho usa-a para decidir se a imagem em cache
 *    das camadas ainda tem resolução suficiente (senão desenha em vetor, sempre nítido) e para não desenhar o que
 *    está fora do ecrã.
 */
internal object StudioRender {
    @Volatile var taperEnds: Boolean = true
    @Volatile var pixelated: Boolean = false
    @Volatile var inkPercent: Int = 35
    @Volatile var view: ViewTransform = ViewTransform()

    /** A reproduzir: as imagens em cache das camadas usam resolução menor (mais frames cabem na memória e cada um custa menos a criar). */
    @Volatile var playing: Boolean = false

    /** Muda para o ecrã se redesenhar (lido por quem desenha, ver [requestRedraw]). */
    var redrawTick by mutableIntStateOf(0)

    private var redrawPosted = false

    /** Pede mais uma imagem do ecrã (para continuar uma imagem feita aos poucos). Pode ser chamado durante o desenho. */
    fun requestRedraw() {
        if (redrawPosted) return
        redrawPosted = true
        Handler(Looper.getMainLooper()).post {
            redrawPosted = false
            redrawTick++
        }
    }

    private var warmed = false

    /** Gera as texturas em segundo plano, uma só vez por arranque da app. */
    @Synchronized fun warmUp() {
        if (warmed) return
        warmed = true
        warmUpTextures()
    }
}
