package com.animationstudio.domain

import java.util.concurrent.atomic.AtomicLong

/**
 * Identidade persistente dos traços. É distinta do token temporário do StrokeRegistry:
 * o ID persiste no JSON e sobrevive a transformações/undo, enquanto o token nativo identifica
 * uma instância concreta do objeto durante a vida do processo.
 */
object StrokeIdentity {
    private val nextId = AtomicLong((System.currentTimeMillis() shl 20).coerceAtLeast(1L))

    fun next(): Long {
        val id = nextId.getAndIncrement()
        check(id > 0L) { "Esgotaram-se os IDs persistentes de traços" }
        return id
    }

    /** Reserva IDs lidos de projetos para evitar colisões com traços criados nesta sessão. */
    fun restore(id: Long): Long {
        require(id > 0L && id < Long.MAX_VALUE) { "ID de traço inválido" }
        nextId.updateAndGet { current -> maxOf(current, id + 1L) }
        return id
    }
}
