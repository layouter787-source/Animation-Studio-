package com.animationstudio.domain

/** Elemento de um desenho: traço de pincel/borracha, preenchimento (balde) ou imagem (seleção/importação). */
data class BrushStroke(
    val points: List<Point>,
    val colorArgb: Int,
    val width: Float,
    val erase: Boolean = false,
    val fill: FillRegion? = null,
    /** 0 = espessura uniforme; 1 = pontas muito afiladas. */
    val taper: Float = 0.6f,
    /** 1 = borda nítida; valores baixos = borda suave (aerógrafo). */
    val hardness: Float = 1f,
    /** Id da predefinição (estilo de carimbo/textura). Vazio = traço contínuo. */
    val brush: String = "",
    /** 0 = normal, 1 = só dentro do desenho existente, 2 = por trás do desenho existente. */
    val mode: Int = 0,
    val image: ImageData? = null,
    /** Identidade estável do traço, preservada ao transformar e guardar/reabrir o projeto. */
    val persistentId: Long = StrokeIdentity.next(),
    /** 0..1: quanto a pressão altera a densidade da tinta sem mudar a espessura. */
    val pressureFlow: Float = 0f,
    /** 0..1: quanto a velocidade altera o fluxo da tinta, sem mudar a espessura. */
    val speedFlow: Float = 0f,
) {
    /** Cache de renderização da UI. Não entra em equals/hashCode/copy. */
    var renderCache: Any? = null

    // A identidade persistente é metadado de propriedade, não conteúdo visual.
    // Mantém a semântica histórica de igualdade para evitar que testes/cache tratem cópias visuais como diferentes.
    override fun equals(other: Any?): Boolean =
        this === other || (other is BrushStroke &&
            points == other.points && colorArgb == other.colorArgb && width == other.width &&
            erase == other.erase && fill == other.fill && taper == other.taper &&
            hardness == other.hardness && brush == other.brush && mode == other.mode && image == other.image &&
            pressureFlow == other.pressureFlow && speedFlow == other.speedFlow)

    override fun hashCode(): Int {
        var result = points.hashCode()
        result = 31 * result + colorArgb
        result = 31 * result + width.hashCode()
        result = 31 * result + erase.hashCode()
        result = 31 * result + (fill?.hashCode() ?: 0)
        result = 31 * result + taper.hashCode()
        result = 31 * result + hardness.hashCode()
        result = 31 * result + brush.hashCode()
        result = 31 * result + mode
        result = 31 * result + (image?.hashCode() ?: 0)
        result = 31 * result + pressureFlow.hashCode()
        result = 31 * result + speedFlow.hashCode()
        return result
    }

    /** Aplica uma transformação. Devolve null se o preenchimento não puder ser reamostrado. */
    fun transformed(m: Affine): BrushStroke? {
        val im = image
        if (im != null) return copy(image = im.transformed(m))
        val f = fill
        if (f != null) {
            val nf = f.transformed(m) ?: return null
            return copy(fill = nf)
        }
        return copy(points = points.map { m.map(it) }, width = width * m.scaleFactor)
    }
}

/** Cada frame tem identidade e conteúdo próprios. */
data class AnimFrame(val id: Long, val strokes: List<BrushStroke> = emptyList())

enum class PlayMode { ONCE, LOOP, PING_PONG }

data class PlaybackStep(val index: Int, val direction: Int, val finished: Boolean)

/** Próximo frame da reprodução. Em PING_PONG os extremos não são repetidos (C++: studio_edit.hpp). */
fun nextPlaybackStep(index: Int, count: Int, mode: PlayMode, direction: Int): PlaybackStep {
    val r = NativeEdit.nPlaybackStep(index, count, mode.ordinal, direction)
    return PlaybackStep(r[0], r[1], r[2] != 0)
}

/** Sequência imutável de frames. Mudar de frame nunca altera o conteúdo de outro frame. */
data class Timeline(val frames: List<AnimFrame>, val current: Int, val nextId: Long) {
    init {
        require(frames.isNotEmpty()) { "A timeline precisa de pelo menos um frame" }
        require(current in frames.indices) { "Frame atual fora dos limites" }
    }

    val count: Int get() = frames.size
    val currentFrame: AnimFrame get() = frames[current]

    fun select(index: Int): Timeline = copy(current = index.coerceIn(0, frames.lastIndex))

    fun addBlankAfterCurrent(): Timeline {
        val list = frames.toMutableList()
        list.add(current + 1, AnimFrame(nextId))
        return Timeline(list, current + 1, nextId + 1)
    }

    fun duplicateCurrent(): Timeline {
        val list = frames.toMutableList()
        list.add(current + 1, currentFrame.copy(id = nextId))
        return Timeline(list, current + 1, nextId + 1)
    }

    fun deleteCurrent(): Timeline {
        if (frames.size == 1) return this
        val list = frames.toMutableList()
        list.removeAt(current)
        return Timeline(list, current.coerceAtMost(list.lastIndex), nextId)
    }

    fun addStrokeToCurrent(stroke: BrushStroke): Timeline {
        val list = frames.toMutableList()
        list[current] = currentFrame.copy(strokes = currentFrame.strokes + stroke)
        return copy(frames = list)
    }

    companion object {
        fun initial(): Timeline = Timeline(listOf(AnimFrame(0)), 0, 1)
    }
}

/** Histórico de desfazer/refazer por instantâneos imutáveis (partilha estrutural, barato). */
data class History<T>(
    val undoStack: List<T> = emptyList(),
    val redoStack: List<T> = emptyList(),
    val limit: Int = 100,
) {
    val canUndo: Boolean get() = undoStack.isNotEmpty()
    val canRedo: Boolean get() = redoStack.isNotEmpty()

    fun record(previous: T): History<T> = copy(undoStack = (undoStack + previous).takeLast(limit), redoStack = emptyList())

    fun undo(current: T): Pair<T, History<T>>? {
        if (undoStack.isEmpty()) return null
        return undoStack.last() to copy(undoStack = undoStack.dropLast(1), redoStack = redoStack + current)
    }

    fun redo(current: T): Pair<T, History<T>>? {
        if (redoStack.isEmpty()) return null
        return redoStack.last() to copy(undoStack = undoStack + current, redoStack = redoStack.dropLast(1))
    }
}
