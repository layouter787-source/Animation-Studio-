package com.animationstudio.ui

import android.os.SystemClock
import androidx.compose.runtime.RememberObserver
import androidx.compose.ui.input.pointer.PointerInputChange
import com.animationstudio.data.NativeGesture

/**
 * Gestos de vários dedos do editor, reconhecidos no motor C++ ([NativeGesture]; regras em studio_gesture.hpp): tocar com 2 dedos
 * desfaz, com 3 refaz, e manter os dedos pousados repete. Esta classe só reencaminha os toques; devolve a máscara de
 * [NativeGesture.UNDO], [NativeGesture.REDO] e [NativeGesture.CANCEL_STROKE] que a interface aplica.
 */
internal class MultiTouch(slopPx: Float) : RememberObserver {
    private var h = NativeGesture.nCreate(slopPx)

    fun reset() = NativeGesture.nReset(h)

    /** Há 2 ou mais dedos pousados que ainda podem ser um toque: a interface não deve começar zoom/pan por causa deles. */
    fun pending(): Boolean = NativeGesture.nPending(h)

    fun down(id: Long, x: Float, y: Float, timeMs: Long): Int = NativeGesture.nDown(h, id.toInt(), x, y, timeMs)

    /** Chamar enquanto há dedos pousados e nada se mexe, para a repetição de quem mantém os dedos. */
    fun tick(): Int = NativeGesture.nTick(h, SystemClock.uptimeMillis())

    /** Reencaminha as mudanças de um evento (dedos que pousaram, mexeram ou levantaram). */
    fun feed(changes: List<PointerInputChange>): Int {
        var mask = 0
        for (c in changes) {
            val id = c.id.value.toInt()
            mask = mask or when {
                c.pressed && !c.previousPressed -> NativeGesture.nDown(h, id, c.position.x, c.position.y, c.uptimeMillis)
                !c.pressed && c.previousPressed -> NativeGesture.nUp(h, id, c.uptimeMillis)
                c.pressed && c.position != c.previousPosition -> NativeGesture.nMove(h, id, c.position.x, c.position.y, c.uptimeMillis)
                else -> 0
            }
        }
        return mask
    }

    private fun close() {
        if (h != 0L) NativeGesture.nDestroy(h)
        h = 0L
    }

    override fun onRemembered() {}
    override fun onForgotten() = close()
    override fun onAbandoned() = close()
}
