package com.animationstudio.data

import com.animationstudio.domain.Project
import java.io.File
import java.io.RandomAccessFile
import java.nio.file.Files
import java.nio.file.StandardCopyOption

/** Como o projeto foi aberto: normal, da cópia de segurança, ou recuperado de um ficheiro estragado. */
enum class LoadHow { NORMAL, FROM_BACKUP, RECOVERED }

class LoadResult(val meta: ProjectMeta, val project: Project, val how: LoadHow)

/**
 * Ficheiros dos projetos numa pasta: <id>.json (+ <id>.bak, a versão anterior). Só lógica de ficheiros (sem Android), para se poder testar.
 *
 * Gravar é sempre uma a uma (várias gravações ao mesmo tempo escreviam no mesmo ficheiro temporário e estragavam o projeto),
 * cada uma num ficheiro temporário próprio, verificado antes de substituir o projeto. A versão anterior fica em .bak (renovada
 * de minuto a minuto, para uma gravação má não apagar a boa). Abrir tenta o ficheiro, depois a cópia, e por fim recupera o que for
 * possível de um ficheiro cortado ou misturado, sem nunca apagar o original.
 */
class ProjectFiles(private val dir: File, private val backupEveryMs: Long = 60_000L, private val clock: () -> Long = System::currentTimeMillis) {
    private val lock = Any()

    init { dir.mkdirs() }

    fun fileOf(id: String) = File(dir, "$id.json")
    fun backupOf(id: String) = File(dir, "$id.bak")

    /** Temporário das versões antigas da app (gravavam sempre neste nome): pode conter uma gravação completa que não chegou a substituir o projeto. */
    private fun oldTmpOf(id: String) = File(dir, "$id.json.tmp")

    /** O ficheiro acaba como um JSON completo (a chaveta final) e a identidade lê-se: apanha ficheiros cortados sem os ler todos. */
    internal fun looksComplete(f: File): Boolean {
        if (!f.isFile || f.length() < 20) return false
        return try {
            RandomAccessFile(f, "r").use { raf ->
                val n = minOf(64L, raf.length()).toInt()
                val tail = ByteArray(n)
                raf.seek(raf.length() - n)
                raf.readFully(tail)
                val last = tail.lastOrNull { it != ' '.code.toByte() && it != '\n'.code.toByte() && it != '\r'.code.toByte() && it != '\t'.code.toByte() }
                last == '}'.code.toByte()
            } && f.bufferedReader().use { ProjectJson.decodeMeta(it) } != null
        } catch (e: Exception) {
            false
        }
    }

    fun save(meta: ProjectMeta, project: Project) {
        synchronized(lock) {
            val target = fileOf(meta.id)
            val tmp = File(dir, "${meta.id}.json.${System.nanoTime()}.tmp")
            try {
                tmp.bufferedWriter(Charsets.UTF_8, 1 shl 16).use { ProjectJson.write(it, meta, project) }
                if (!looksComplete(tmp)) throw java.io.IOException("a gravação ficou incompleta")
                val bak = backupOf(meta.id)
                if (target.exists() && (!bak.exists() || clock() - bak.lastModified() >= backupEveryMs) && looksComplete(target)) {
                    Files.move(target.toPath(), bak.toPath(), StandardCopyOption.REPLACE_EXISTING)
                    bak.setLastModified(clock())
                }
                try {
                    Files.move(tmp.toPath(), target.toPath(), StandardCopyOption.REPLACE_EXISTING, StandardCopyOption.ATOMIC_MOVE)
                } catch (e: java.nio.file.AtomicMoveNotSupportedException) {
                    Files.move(tmp.toPath(), target.toPath(), StandardCopyOption.REPLACE_EXISTING)
                }
            } finally {
                if (tmp.exists()) tmp.delete()
            }
        }
    }

    /** Leitor do ficheiro que avisa quanto já leu (0..1): é o progresso de abrir e importar. */
    private fun reader(f: File, onProgress: ((Float) -> Unit)?): java.io.Reader {
        val total = f.length().coerceAtLeast(1L).toFloat()
        var read = 0L
        var lastReported = -1
        val raw = object : java.io.FilterInputStream(f.inputStream()) {
            private fun count(n: Int) {
                if (n > 0 && onProgress != null) {
                    read += n
                    val pct = (read * 100 / total).toInt()
                    if (pct != lastReported) { lastReported = pct; onProgress(read / total) }
                }
            }
            override fun read(): Int = super.read().also { if (it >= 0) count(1) }
            override fun read(b: ByteArray, off: Int, len: Int): Int = super.read(b, off, len).also { count(it) }
        }
        return raw.bufferedReader(Charsets.UTF_8)
    }

    private fun strict(f: File, onProgress: ((Float) -> Unit)? = null): Pair<ProjectMeta, Project>? =
        if (!f.isFile) null else try { reader(f, onProgress).use { ProjectJson.decode(it) } } catch (e: Exception) { null }

    private fun lenient(f: File, fallback: ProjectMeta): Pair<ProjectMeta, Project>? =
        if (!f.isFile) null else try { f.bufferedReader().use { ProjectJson.decodeLenient(it, fallback) } } catch (e: Exception) { null }

    /** Abre o projeto; null só se nem a recuperação salvou nada. Nunca apaga nem altera os ficheiros que não conseguiu ler. */
    fun load(id: String, onProgress: ((Float) -> Unit)? = null): LoadResult? {
        synchronized(lock) {
            val main = fileOf(id)
            val bak = backupOf(id)
            strict(main, onProgress)?.let { return LoadResult(it.first, it.second, LoadHow.NORMAL) }
            val old = oldTmpOf(id)
            strict(old)?.let { keepCorrupt(main, id); return LoadResult(it.first, it.second, LoadHow.FROM_BACKUP) }
            strict(bak)?.let { keepCorrupt(main, id); return LoadResult(it.first, it.second, LoadHow.FROM_BACKUP) }
            val now = clock()
            val fallback = metaOf(bak) ?: metaOf(main) ?: metaOf(old) ?: ProjectMeta(id, "Projeto recuperado", 12, 1280, 720, now, now)
            for (f in listOf(main, old, bak)) lenient(f, fallback)?.let { keepCorrupt(main, id); return LoadResult(it.first, it.second, LoadHow.RECOVERED) }
            return null
        }
    }

    private fun metaOf(f: File): ProjectMeta? =
        if (!f.isFile) null else try { f.bufferedReader().use { ProjectJson.decodeMeta(it) } } catch (e: Exception) { null }

    /** Guarda uma cópia do ficheiro que não abriu (uma vez), para nunca se perder o original. */
    private fun keepCorrupt(main: File, id: String) {
        try {
            val keep = File(dir, "$id.corrupt")
            if (main.isFile && !keep.exists() && !looksComplete(main)) Files.copy(main.toPath(), keep.toPath())
        } catch (e: Exception) {
        }
    }

    /** Identidade de todos os projetos (da cópia de segurança, quando o ficheiro principal não se lê). */
    fun list(): List<ProjectMeta> {
        val ids = (dir.listFiles() ?: emptyArray()).mapNotNull { f ->
            when {
                f.name.endsWith(".json") -> f.name.removeSuffix(".json")
                f.name.endsWith(".json.tmp") -> f.name.removeSuffix(".json.tmp")
                f.name.endsWith(".bak") -> f.name.removeSuffix(".bak")
                else -> null
            }
        }.toSet()
        return ids.mapNotNull { id -> metaOf(fileOf(id)) ?: metaOf(backupOf(id)) ?: metaOf(oldTmpOf(id)) }.sortedByDescending { it.modifiedAt }
    }

    /** Põe na pasta um ficheiro de projeto vindo de fora (importar). Devolve a identidade, ou null se não é um projeto válido/recuperável.
     *  Se já existe um projeto com o mesmo id, o importado ganha um id novo (não substitui nada). */
    fun import(source: File, onProgress: ((Float) -> Unit)? = null, newId: () -> String): ProjectMeta? {
        val now = clock()
        val fallback = ProjectMeta(newId(), "Projeto importado", 12, 1280, 720, now, now)
        val r = strict(source, onProgress) ?: lenient(source, fallback) ?: return null
        var meta = r.first
        if (fileOf(meta.id).exists() || backupOf(meta.id).exists()) meta = meta.copy(id = newId())
        meta = meta.copy(modifiedAt = now)
        save(meta, r.second)
        return meta
    }

    fun delete(id: String) {
        synchronized(lock) {
            fileOf(id).delete()
            backupOf(id).delete()
            File(dir, "$id.corrupt").delete()
            oldTmpOf(id).delete()
        }
    }
}
