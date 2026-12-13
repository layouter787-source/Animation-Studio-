package com.animationstudio.data

import java.io.Reader
import java.io.Writer

/**
 * Escritor de JSON em fluxo: escreve direto para o [Writer] (ficheiro), sem árvore de objetos nem string gigante na memória.
 * Os números decimais usam a forma mais curta que volta ao mesmo valor (123.456 em vez de 123.4560012817383).
 */
internal class JsonOut(private val w: Writer) {
    private var first = true
    private val stack = ArrayList<Boolean>()

    private fun sep() {
        if (!first) w.write(','.code)
        first = false
    }

    fun beginObject(): JsonOut { sep(); w.write('{'.code); stack.add(first); first = true; return this }
    fun endObject(): JsonOut { w.write('}'.code); first = false; if (stack.isNotEmpty()) stack.removeAt(stack.lastIndex); return this }
    fun beginArray(): JsonOut { sep(); w.write('['.code); stack.add(first); first = true; return this }
    fun endArray(): JsonOut { w.write(']'.code); first = false; if (stack.isNotEmpty()) stack.removeAt(stack.lastIndex); return this }

    /** Chave de um objeto: o valor que se segue não leva vírgula antes. */
    fun name(k: String): JsonOut { sep(); string(k); w.write(':'.code); first = true; return this }

    private fun string(s: String) {
        w.write('"'.code)
        for (ch in s) {
            when {
                ch == '"' -> w.write("\\\"")
                ch == '\\' -> w.write("\\\\")
                ch == '\n' -> w.write("\\n")
                ch == '\r' -> w.write("\\r")
                ch == '\t' -> w.write("\\t")
                ch < ' ' -> w.write(String.format("\\u%04x", ch.code))
                else -> w.write(ch.code)
            }
        }
        w.write('"'.code)
    }

    fun value(s: String): JsonOut { sep(); string(s); return this }
    fun value(v: Int): JsonOut { sep(); w.write(v.toString()); return this }
    fun value(v: Long): JsonOut { sep(); w.write(v.toString()); return this }
    fun value(v: Boolean): JsonOut { sep(); w.write(if (v) "true" else "false"); return this }
    fun value(v: Float): JsonOut { sep(); w.write(if (v.isNaN() || v.isInfinite()) "0" else v.toString()); return this }
    fun value(v: Double): JsonOut { sep(); w.write(if (v.isNaN() || v.isInfinite()) "0" else v.toString()); return this }

    /** Texto em base64 escrito aos bocados (sem criar a string toda em memória). */
    fun base64(bytes: ByteArray): JsonOut {
        sep()
        w.write('"'.code)
        val enc = java.util.Base64.getEncoder()
        val chunk = 3 * 16384
        var i = 0
        while (i < bytes.size) {
            val n = minOf(chunk, bytes.size - i)
            w.write(enc.encodeToString(bytes.copyOfRange(i, i + n)))
            i += n
        }
        w.write('"'.code)
        return this
    }
}

/** Leitor de JSON em fluxo: lê do [Reader] aos pedaços; a memória gasta não depende do tamanho do ficheiro. */
internal class JsonIn(private val r: Reader) {
    private val buf = CharArray(1 shl 14)
    private var pos = 0
    private var lim = 0

    private fun fill(): Boolean {
        if (pos < lim) return true
        lim = r.read(buf, 0, buf.size)
        pos = 0
        return lim > 0
    }

    private fun peek(): Int {
        while (true) {
            if (!fill()) return -1
            val c = buf[pos]
            if (c == ' ' || c == '\n' || c == '\r' || c == '\t') pos++ else return c.code
        }
    }

    private fun next(): Int = if (fill()) buf[pos++].code else -1

    private fun expect(c: Char) {
        if (peek() != c.code) throw IllegalStateException("JSON inválido: esperava '$c'")
        pos++
    }

    fun beginObject() = expect('{')
    fun endObject() = expect('}')
    fun beginArray() = expect('[')
    fun endArray() = expect(']')

    /** Há mais um elemento no objeto ou na lista atual (consome a vírgula que o separa do anterior). */
    fun hasNext(): Boolean {
        var c = peek()
        if (c == ','.code) { pos++; c = peek() }
        return c != '}'.code && c != ']'.code && c != -1
    }

    fun nextName(): String {
        val s = nextString()
        expect(':')
        return s
    }

    fun nextString(): String {
        expect('"')
        val sb = StringBuilder()
        while (true) {
            val c = next()
            if (c == -1) throw IllegalStateException("JSON inválido: texto por fechar")
            if (c == '"'.code) break
            if (c == '\\'.code) {
                when (val e = next()) {
                    'n'.code -> sb.append('\n')
                    'r'.code -> sb.append('\r')
                    't'.code -> sb.append('\t')
                    'b'.code -> sb.append('\b')
                    'f'.code -> sb.append('\u000c')
                    'u'.code -> {
                        var code = 0
                        repeat(4) { code = code * 16 + Character.digit(next(), 16).also { d -> if (d < 0) throw IllegalStateException("JSON inválido: \\u") } }
                        sb.append(code.toChar())
                    }
                    -1 -> throw IllegalStateException("JSON inválido: texto por fechar")
                    else -> sb.append(e.toChar())  // \" \\ \/
                }
            } else {
                sb.append(c.toChar())
            }
        }
        return sb.toString()
    }

    private fun skipString() {
        expect('"')
        while (true) {
            val c = next()
            if (c == -1) throw IllegalStateException("JSON inválido: texto por fechar")
            if (c == '"'.code) return
            if (c == '\\'.code) next()
        }
    }

    private fun token(): String {
        val sb = StringBuilder()
        // Valores seguidos numa lista fixa ([a,b]) chegam aqui com a vírgula do anterior à frente.
        if (peek() == ','.code) { pos++; peek() }
        while (true) {
            if (!fill()) break
            val c = buf[pos]
            if (c == ',' || c == '}' || c == ']' || c == ' ' || c == '\n' || c == '\r' || c == '\t' || c == ':') break
            sb.append(c)
            pos++
        }
        if (sb.isEmpty()) throw IllegalStateException("JSON inválido: valor em falta")
        return sb.toString()
    }

    fun nextFloat(): Float = token().toFloat()
    fun nextDouble(): Double = token().toDouble()
    fun nextLong(): Long { val t = token(); return t.toLongOrNull() ?: t.toDouble().toLong() }
    fun nextInt(): Int { val t = token(); return t.toIntOrNull() ?: t.toDouble().toInt() }
    fun nextBoolean(): Boolean = when (val t = token()) {
        "true" -> true
        "false" -> false
        else -> throw IllegalStateException("JSON inválido: booleano '$t'")
    }

    /** Lista de números como floats, sem objetos intermédios. */
    fun nextFloats(): FloatArray {
        beginArray()
        var a = FloatArray(16)
        var n = 0
        while (hasNext()) {
            if (n == a.size) a = a.copyOf(n * 2)
            a[n++] = nextFloat()
        }
        endArray()
        return a.copyOf(n)
    }

    fun nextInts(): IntArray {
        beginArray()
        var a = IntArray(16)
        var n = 0
        while (hasNext()) {
            if (n == a.size) a = a.copyOf(n * 2)
            a[n++] = nextInt()
        }
        endArray()
        return a.copyOf(n)
    }

    /** Salta o valor seguinte (objeto, lista, texto ou número) sem o guardar. */
    fun skipValue() {
        when (peek()) {
            '{'.code -> {
                beginObject()
                while (hasNext()) { skipString(); expect(':'); skipValue() }
                endObject()
            }
            '['.code -> {
                beginArray()
                while (hasNext()) skipValue()
                endArray()
            }
            '"'.code -> skipString()
            else -> token()
        }
    }
}
