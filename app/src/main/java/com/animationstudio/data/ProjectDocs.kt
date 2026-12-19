package com.animationstudio.data

import com.animationstudio.domain.Affine
import com.animationstudio.domain.BrushStroke
import com.animationstudio.domain.Drawing
import com.animationstudio.domain.FillRegion
import com.animationstudio.domain.ImageData
import com.animationstudio.domain.ImageSource
import com.animationstudio.domain.Layer
import com.animationstudio.domain.LayerKind
import com.animationstudio.domain.Point
import com.animationstudio.domain.Project
import java.io.File
import java.io.IOException
import java.nio.file.Files
import java.nio.file.StandardCopyOption

/** Projeto aberto: o handle do motor C++ e o que já foi entregue (para só entregar o que mudou). */
internal class OpenDoc(val handle: Long) {
    /** Desenho -> lista de traços entregue. A lista é a mesma instância enquanto o desenho não muda (ver StrokeRegistry). */
    val sent = HashMap<Long, List<BrushStroke>>()
}

/**
 * Projetos no formato novo: <id>.anp (diário binário com checksums, escrito pelo motor C++) + <id>.anp.info (identidade, para a
 * lista) + <id>.anp.bak (versão anterior à última compactação). Só lógica de ficheiros e conversão; o disco é do C++.
 *
 * Gravar entrega ao C++ só os desenhos que mudaram, mais a estrutura (cena e camadas, que são pequenas), e o C++ acrescenta ao
 * ficheiro só o que mudou. O ficheiro nunca é reescrito por inteiro (só na compactação, atómica), por isso uma falha a meio
 * deixa sempre o último estado confirmado. Nunca apaga os ficheiros antigos (.json): ficam como cópia de segurança.
 */
class ProjectDocs(private val dir: File, private val clock: () -> Long = System::currentTimeMillis) {
    private val lock = Any()
    private val open = HashMap<String, OpenDoc>()

    init { dir.mkdirs() }

    fun fileOf(id: String) = File(dir, "$id.anp")
    fun backupOf(id: String) = File(dir, "$id.anp.bak")
    fun has(id: String) = fileOf(id).isFile

    // ---------- gravar ----------

    fun save(meta: ProjectMeta, project: Project) {
        synchronized(lock) {
            val d = open[meta.id] ?: openDoc(meta.id, create = !has(meta.id)) ?: throw IOException(NativeDoc.nLastError())
            try {
                deliver(d, meta, project)
                val r = NativeDoc.nCommit(d.handle)
                if (r.size < 5 || r[0] != 1L) throw IOException(NativeDoc.nLastError())
            } catch (e: Exception) {
                // Estado incerto: larga o handle; a próxima gravação reabre o último estado confirmado e entrega tudo de novo.
                closeDoc(meta.id)
                throw if (e is IOException) e else IOException(e.message, e)
            }
        }
    }

    private fun openDoc(id: String, create: Boolean): OpenDoc? {
        val h = NativeDoc.nOpen(fileOf(id).path, create)
        if (h == 0L) return null
        return OpenDoc(h).also { open[id] = it }
    }

    private fun closeDoc(id: String) {
        open.remove(id)?.let { NativeDoc.nClose(it.handle) }
    }

    private fun deliver(d: OpenDoc, meta: ProjectMeta, project: Project) {
        val h = d.handle
        NativeDoc.nSetMeta(h, "id", meta.id)
        NativeDoc.nSetMeta(h, "name", meta.name)
        NativeDoc.nSetMeta(h, "fps", meta.fps.toString())
        NativeDoc.nSetMeta(h, "w", meta.width.toString())
        NativeDoc.nSetMeta(h, "h", meta.height.toString())
        NativeDoc.nSetMeta(h, "created", meta.createdAt.toString())
        NativeDoc.nSetMeta(h, "modified", meta.modifiedAt.toString())
        NativeDoc.nSetMeta(h, "type", meta.type.name)
        val frameIds = project.frameIds
        NativeDoc.nSetScene(h, project.currentFrame, frameIds.size, project.nextId)
        val layers = project.layers
        val seen = HashSet<Long>()
        val keep = ArrayList<Long>()
        layers.forEachIndexed { i, l ->
            var n = frameIds.size
            val frames = LongArray(n) { l.cels[frameIds[it]] ?: -1L }
            while (n > 1 && frames[n - 1] == -1L) n--  // frames vazios no fim não contam
            NativeDoc.nSetLayer(
                h, i, l.id, l.name, if (l.kind == LayerKind.SCENERY) 1 else 0, l.opacityPercent, l.visible,
                TAIL_EMPTY, frames.copyOf(n), l.drawings.keys.toLongArray(),
            )
            for (dr in l.drawings.values) {
                if (!seen.add(dr.id)) throw IOException("desenho repetido em duas camadas (${dr.id})")
                keep.add(dr.id)
                if (d.sent[dr.id] !== dr.strokes) sendDrawing(h, dr)
            }
        }
        NativeDoc.nTrimLayers(h, layers.size)
        NativeDoc.nKeepDrawings(h, keep.toLongArray())
        d.sent.keys.retainAll(seen)
        for (l in layers) for (dr in l.drawings.values) d.sent[dr.id] = dr.strokes
    }

    private fun sendDrawing(h: Long, d: Drawing) {
        NativeDoc.nBeginDrawing(h, d.id)
        for (s in d.strokes) {
            val pts = s.points
            val n = pts.size
            val xy = FloatArray(n * 2)
            var anyP = false
            var anyT = false
            for (i in 0 until n) {
                val pt = pts[i]
                xy[2 * i] = pt.x
                xy[2 * i + 1] = pt.y
                if (pt.p != 1f) anyP = true
                if (pt.t != 0f) anyT = true
            }
            val pr = if (anyP) FloatArray(n) { pts[it].p } else null
            val tm = if (anyT) FloatArray(n) { pts[it].t } else null
            val f = s.fill
            val fill = if (f == null) null else IntArray(5 + f.runs.size).also {
                it[0] = f.x; it[1] = f.y; it[2] = f.w; it[3] = f.h; it[4] = f.unit.toRawBits()
                for (k in f.runs.indices) it[5 + k] = f.runs[k]
            }
            val im = s.image
            val img = if (im == null) null else floatArrayOf(
                im.source.w.toFloat(), im.source.h.toFloat(), im.m.a, im.m.b, im.m.c, im.m.d, im.m.tx, im.m.ty,
            )
            NativeDoc.nAddStroke(h, s.colorArgb, s.width, s.taper, s.hardness, s.erase, s.mode, s.brush, xy, pr, tm, fill, im?.source?.png, img)
        }
        NativeDoc.nEndDrawing(h)
    }

    // ---------- abrir ----------

    /** Abre o projeto no formato novo. Se o ficheiro não abre, tenta a cópia (.bak) e guarda o estragado em .corrupt. null se nenhum abre. */
    fun load(id: String): LoadResult? {
        synchronized(lock) {
            if (!has(id)) return null
            readOpen(id, LoadHow.NORMAL)?.let { return it }
            val bak = backupOf(id)
            if (!bak.isFile) return null
            val main = fileOf(id)
            return try {
                val keep = File(dir, "$id.anp.corrupt")
                if (!keep.exists()) Files.copy(main.toPath(), keep.toPath())
                Files.copy(bak.toPath(), main.toPath(), StandardCopyOption.REPLACE_EXISTING)
                readOpen(id, LoadHow.FROM_BACKUP)
            } catch (e: Exception) {
                null
            }
        }
    }

    private fun readOpen(id: String, how: LoadHow): LoadResult? {
        closeDoc(id)
        val d = openDoc(id, create = false) ?: return null
        val r = readProject(d, id)
        if (r == null) closeDoc(id)
        return r?.let { LoadResult(it.first, it.second, how) }
    }

    /**
     * Converte um ficheiro (JSON v1 antigo, ou ficheiro de projeto) para [dest] (<id>.anp) com o motor C++, a ler aos pedaços para
     * mostrar o progresso. Nunca toca no ficheiro de origem. null se o C++ não conseguiu aproveitar nada.
     */
    fun convert(id: String, source: File, dest: File, fallback: ProjectMeta, onProgress: ((Float) -> Unit)?): LoadResult? {
        synchronized(lock) {
            closeDoc(id)
            val buf = NativeDoc.nImportBegin()
            val total = source.length().coerceAtLeast(1L).toFloat()
            try {
                source.inputStream().use { input ->
                    val chunk = ByteArray(1 shl 20)
                    var read = 0L
                    while (true) {
                        val n = input.read(chunk)
                        if (n < 0) break
                        NativeDoc.nImportAppend(buf, chunk, n)
                        read += n
                        onProgress?.invoke(0.8f * read / total)
                    }
                }
            } catch (e: Exception) {
                NativeDoc.nImportFinish(buf, dest.path + ".discard", emptyArray()).let { if (it != 0L) NativeDoc.nClose(it) }
                File(dest.path + ".discard").delete()
                return null
            }
            val kv = arrayOf(
                "id", fallback.id, "name", fallback.name, "fps", fallback.fps.toString(), "w", fallback.width.toString(),
                "h", fallback.height.toString(), "created", fallback.createdAt.toString(), "modified", fallback.modifiedAt.toString(),
                "type", fallback.type.name,
            )
            val h = NativeDoc.nImportFinish(buf, dest.path, kv)
            if (h == 0L) return null
            val d = OpenDoc(h)
            open[id] = d
            val report = NativeDoc.nImportReport(h)
            val r = readProject(d, id)
            if (r == null) { closeDoc(id); dest.delete(); return null }
            onProgress?.invoke(1f)
            return LoadResult(r.first, r.second, if (report.isNotEmpty() && report[0] == 1L) LoadHow.RECOVERED else LoadHow.NORMAL)
        }
    }

    /** Põe na pasta um ficheiro de projeto de fora. Se o id dele já existe ([taken]), o importado ganha um id novo. */
    fun importFile(source: File, newId: () -> String, taken: (String) -> Boolean, onProgress: ((Float) -> Unit)?): ProjectMeta? {
        val now = clock()
        val tmpId = newId()
        val fallback = ProjectMeta(tmpId, "Projeto importado", 12, 1280, 720, now, now)
        val r = convert(tmpId, source, fileOf(tmpId), fallback, onProgress) ?: return null
        synchronized(lock) {
            val d = open[tmpId] ?: return null
            // O id que o projeto trazia (readProject usa sempre o id da pasta, por isso lê-se aqui do documento).
            val kv = NativeDoc.nMeta(d.handle)
            var storedId: String? = null
            var i = 0
            while (i + 1 < kv.size) { if (kv[i] == "id") storedId = kv[i + 1]; i += 2 }
            val wanted = storedId?.takeIf { it.isNotBlank() && it.all { c -> c.isLetterOrDigit() || c == '-' || c == '_' } }
            val finalId = if (wanted != null && wanted != tmpId && !taken(wanted) && !has(wanted)) wanted else tmpId
            val meta = r.meta.copy(id = finalId, modifiedAt = now)
            NativeDoc.nSetMeta(d.handle, "id", finalId)
            NativeDoc.nSetMeta(d.handle, "modified", now.toString())
            val c = NativeDoc.nCommit(d.handle)
            closeDoc(tmpId)
            if (c.isEmpty() || c[0] != 1L) { fileOf(tmpId).delete(); File(fileOf(tmpId).path + ".info").delete(); return null }
            if (finalId != tmpId) {
                try {
                    Files.move(fileOf(tmpId).toPath(), fileOf(finalId).toPath(), StandardCopyOption.REPLACE_EXISTING)
                    val info = File(fileOf(tmpId).path + ".info")
                    if (info.exists()) Files.move(info.toPath(), File(fileOf(finalId).path + ".info").toPath(), StandardCopyOption.REPLACE_EXISTING)
                } catch (e: Exception) {
                    return null
                }
            }
            return meta
        }
    }

    // ---------- imagem de um frame ----------

    /** Compõe um frame de um projeto aberto em ARGB (w*h inteiros em [out]), no motor C++. false se o projeto não está aberto. */
    fun renderFrame(id: String, frame: Int, w: Int, h: Int, out: IntArray): Boolean = synchronized(lock) {
        val d = open[id] ?: return false
        NativeDoc.nRenderFrame(d.handle, frame, w, h, out)
    }

    // ---------- lista e apagar ----------

    /** Identidade dos projetos no formato novo, lida dos pequenos ficheiros .info (sem abrir os projetos). */
    fun list(): List<ProjectMeta> {
        val files = (dir.listFiles() ?: emptyArray()).filter { it.isFile && it.name.endsWith(".anp") }
        return files.mapNotNull { f ->
            val id = f.name.removeSuffix(".anp")
            val kv = NativeDoc.nPeekInfo(f.path)
            val m = HashMap<String, String>()
            if (kv != null) {
                var i = 0
                while (i + 1 < kv.size) { m[kv[i]] = kv[i + 1]; i += 2 }
            }
            metaOf(m, id)
        }
    }

    fun delete(id: String) {
        synchronized(lock) {
            closeDoc(id)
            for (suffix in listOf("", ".info", ".bak", ".corrupt", ".compact", ".import", ".info.tmp")) File(dir, "$id.anp$suffix").delete()
        }
    }

    // ---------- conversão documento -> Project ----------

    private fun metaOf(m: Map<String, String>, id: String): ProjectMeta? {
        if (m.isEmpty()) return null
        return ProjectMeta(
            id = id,
            name = m["name"] ?: "Projeto",
            fps = m["fps"]?.toIntOrNull() ?: 12,
            width = m["w"]?.toIntOrNull() ?: 1280,
            height = m["h"]?.toIntOrNull() ?: 720,
            createdAt = m["created"]?.toLongOrNull() ?: 0L,
            modifiedAt = m["modified"]?.toLongOrNull() ?: 0L,
            type = m["type"]?.let { t -> ProjectType.values().firstOrNull { it.name == t } } ?: ProjectType.TRADITIONAL,
        )
    }

    /** Lê o documento aberto para um Project. Os frames passam a ser posições (ids novos); cada camada traz o que mostra em cada um. */
    private fun readProject(d: OpenDoc, id: String): Pair<ProjectMeta, Project>? {
        val h = d.handle
        val kv = NativeDoc.nMeta(h)
        val m = HashMap<String, String>()
        var i = 0
        while (i + 1 < kv.size) { m[kv[i]] = kv[i + 1]; i += 2 }
        val meta = metaOf(m, id) ?: return null
        val sc = NativeDoc.nScene(h)
        val layerCount = sc[4].toInt()
        val len = sc[3].toInt()
        if (layerCount <= 0 || len <= 0) return null
        var next = sc[2]
        val frameIds = List(len) { next + it }
        next += len
        val made = HashMap<Long, Drawing>()
        fun drawingOf(did: Long): Drawing? {
            made[did]?.let { return it }
            val n = NativeDoc.nDrawingStrokes(h, did)
            if (n < 0) return null
            val strokes = ArrayList<BrushStroke>(n)
            for (k in 0 until n) NativeDoc.nStroke(h, did, k)?.let { strokes.add(strokeOf(it)) }
            return Drawing(did, strokes).also { made[did] = it }
        }
        val layers = ArrayList<Layer>(layerCount)
        for (li in 0 until layerCount) {
            val info = NativeDoc.nLayer(h, li)
            if (info.size < 5) return null
            val drawings = LinkedHashMap<Long, Drawing>()
            for (did in NativeDoc.nLayerDrawings(h, li)) drawingOf(did)?.let { drawings[did] = it }
            val cels = LinkedHashMap<Long, Long>()
            val shown = NativeDoc.nLayerCels(h, li, len)
            for (t in shown.indices) {
                val did = shown[t]
                if (did < 0) continue
                if (!drawings.containsKey(did)) drawingOf(did)?.let { drawings[did] = it } ?: continue
                cels[frameIds[t]] = did
            }
            layers.add(
                Layer(
                    id = info[0], name = NativeDoc.nLayerName(h, li), kind = if (info[1] == 1L) LayerKind.SCENERY else LayerKind.DRAWING,
                    opacityPercent = info[2].toInt(), visible = info[3] != 0L, drawings = drawings, cels = cels,
                ),
            )
        }
        val project = Project(frameIds, layers, sc[0].toInt().coerceIn(0, len - 1), next)
        d.sent.clear()
        for (l in project.layers) for ((did, dr) in l.drawings) d.sent[did] = dr.strokes
        return meta to project
    }

    private fun strokeOf(a: Array<Any?>): BrushStroke {
        val head = a[0] as FloatArray
        val ints = a[1] as IntArray
        val xy = a[3] as FloatArray
        val pr = a[4] as FloatArray?
        val tm = a[5] as FloatArray?
        val n = xy.size / 2
        val points = ArrayList<Point>(n)
        for (k in 0 until n) points.add(Point(xy[2 * k], xy[2 * k + 1], pr?.get(k) ?: 1f, tm?.get(k) ?: 0f))
        val fa = a[6] as IntArray?
        val fill = if (fa == null || fa.size < 5) null else FillRegion(fa[0], fa[1], fa[2], fa[3], Float.fromBits(fa[4]), fa.asList().subList(5, fa.size))
        val png = a[7] as ByteArray?
        val ia = a[8] as FloatArray?
        val image = if (png == null || ia == null || ia.size < 8) null else
            ImageData(ImageSource(png, ia[0].toInt(), ia[1].toInt()), Affine(ia[2], ia[3], ia[4], ia[5], ia[6], ia[7]))
        return BrushStroke(
            points = points, colorArgb = ints[0], width = head[0], erase = ints[1] != 0, fill = fill, taper = head[1],
            hardness = head[2], brush = a[2] as String, mode = ints[2], image = image,
        )
    }

    private companion object {
        const val TAIL_EMPTY = 1  // como os projetos antigos: depois do último frame a camada não mostra nada
    }
}
