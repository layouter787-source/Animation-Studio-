package com.animationstudio.data

/**
 * Gestos de vários dedos reconhecidos no motor C++ (ver studio_gesture.hpp): 2 dedos a tocar desfazem, 3 refazem, e manter os dedos
 * pousados repete. A interface só reencaminha cada toque (pousar, mover, levantar) e chama [nTick] a cada frame enquanto há dedos
 * pousados. Cada chamada devolve uma máscara de [UNDO], [REDO] e [CANCEL_STROKE].
 */
object NativeGesture {
    const val UNDO = 1
    const val REDO = 2
    /** O 2.º dedo pousou a tempo: deitar fora o traço que o 1.º dedo tinha começado. */
    const val CANCEL_STROKE = 4

    init {
        val path = System.getProperty("studio.native.path")
        if (path != null) System.load(path) else System.loadLibrary("animation_engine")
    }

    /** [slop]: quanto um dedo pode andar (em píxeis do ecrã) sem deixar de ser um toque. */
    @JvmStatic external fun nCreate(slop: Float): Long
    @JvmStatic external fun nDestroy(h: Long)
    @JvmStatic external fun nDown(h: Long, id: Int, x: Float, y: Float, timeMs: Long): Int
    @JvmStatic external fun nMove(h: Long, id: Int, x: Float, y: Float, timeMs: Long): Int
    @JvmStatic external fun nUp(h: Long, id: Int, timeMs: Long): Int
    @JvmStatic external fun nTick(h: Long, timeMs: Long): Int
    /** Há dois ou mais dedos pousados que ainda podem vir a ser um toque. */
    @JvmStatic external fun nPending(h: Long): Boolean
    @JvmStatic external fun nReset(h: Long)
}
