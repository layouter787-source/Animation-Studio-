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
import java.io.Reader
import java.io.StringReader
import java.io.StringWriter
import java.io.Writer

/** Tipo de animação escolhido ao criar o projeto. */
enum class ProjectType { TRADITIONAL, RIGGED }

data class ProjectMeta(
    val id: String,
    val name: String,
    val fps: Int,
    val width: Int,
    val height: Int,
    val createdAt: Long,
    val modifiedAt: Long,
    val type: ProjectType = ProjectType.TRADITIONAL,
)

/** Formato de ficheiro v1 (JSON). Um ficheiro corrompido devolve null em vez de rebentar. */
object ProjectJson {
    private const val VERSION = 1

    /** Texto JSON do projeto (para testes e projetos pequenos). Para gravar usa-se [write], que não passa por uma string. */
    fun encode(meta: ProjectMeta, p: Project): String {
        val sw = StringWriter()
        write(sw, meta, p)
        return sw.toString()
    }

    /** Escreve o projeto em fluxo, direto para [out]: a memória gasta não depende do tamanho do projeto. Os dados da identidade vêm primeiro. */
    fun write(out: Writer, meta: ProjectMeta, p: Project) {
        val j = JsonOut(out)
        j.beginObject()
        j.name("v").value(VERSION)
        j.name("id").value(meta.id)
        j.name("name").value(meta.name)
        j.name("fps").value(meta.fps)
        j.name("w").value(meta.width)
        j.name("h").value(meta.height)
        j.name("created").value(meta.createdAt)
        j.name("modified").value(meta.modifiedAt)
        j.name("type").value(meta.type.name)
        j.name("nextId").value(p.nextId)
        j.name("currentFrame").value(p.currentFrame)
        j.name("frameIds").beginArray()
        for (f in p.frameIds) j.value(f)
        j.endArray()
        j.name("layers").beginArray()
        for (l in p.layers) {
            j.beginObject()
            j.name("id").value(l.id)
            j.name("name").value(l.name)
            j.name("kind").value(l.kind.name)
            j.name("opacity").value(l.opacityPercent)
            j.name("visible").value(l.visible)
            j.name("drawings").beginArray()
            for (d in l.drawings.values) {
                j.beginObject()
                j.name("id").value(d.id)
                j.name("strokes").beginArray()
                for (s in d.strokes) writeStroke(j, s)
                j.endArray()
                j.endObject()
            }
            j.endArray()
            j.name("cels").beginArray()
            for ((frameId, drawingId) in l.cels) {
                j.beginArray().value(frameId).value(drawingId).endArray()
            }
            j.endArray()
            j.endObject()
        }
        j.endArray()
        j.endObject()
        out.flush()
    }

    private fun writeStroke(j: JsonOut, s: BrushStroke) {
        j.beginObject()
        j.name("c").value(s.colorArgb)
        j.name("w").value(s.width)
        j.name("e").value(s.erase)
        j.name("t").value(s.taper)
        j.name("k").value(s.hardness)
        if (s.brush.isNotEmpty()) j.name("b").value(s.brush)
        if (s.mode != 0) j.name("m").value(s.mode)
        j.name("p").beginArray()
        for (pt in s.points) { j.value(pt.x); j.value(pt.y) }
        j.endArray()
        // Pressão real da caneta por ponto; só se guarda quando algum ponto tem pressão registada.
        if (s.points.any { it.p != 1f }) {
            j.name("q").beginArray()
            for (pt in s.points) j.value(Math.round(pt.p.toDouble() * 1000.0) / 1000.0)
            j.endArray()
        }
        // Instante de cada ponto (ms desde o início do traço): decide a velocidade e, com ela, as pontas. Só se há tempos.
        if (s.points.any { it.t != 0f }) {
            j.name("tm").beginArray()
            for (pt in s.points) j.value(Math.round(pt.t.toDouble() * 10.0) / 10.0)
            j.endArray()
        }
        val f = s.fill
        if (f != null) {
            j.name("f").beginObject()
            j.name("x").value(f.x)
            j.name("y").value(f.y)
            j.name("w").value(f.w)
            j.name("h").value(f.h)
            j.name("u").value(f.unit)
            j.name("r").beginArray()
            for (r in f.runs) j.value(r)
            j.endArray()
            j.endObject()
        }
        val im = s.image
        if (im != null) {
            j.name("i").beginObject()
            j.name("w").value(im.source.w)
            j.name("h").value(im.source.h)
            j.name("png"); j.base64(im.source.png)
            j.name("m").beginArray()
            j.value(im.m.a); j.value(im.m.b); j.value(im.m.c); j.value(im.m.d); j.value(im.m.tx); j.value(im.m.ty)
            j.endArray()
            j.endObject()
        }
        j.endObject()
    }

    // ---- leitura em fluxo: aceita as chaves por qualquer ordem (os ficheiros antigos foram escritos com a ordem do org.json) ----

    private class MetaFields {
        var v = -1
        var id: String? = null
        var name: String? = null
        var fps = -1
        var w = -1
        var h = -1
        var created = -1L
        var modified = -1L
        var type: String? = null

        /** Lê o valor se [key] é um campo da identidade; falso se não é. */
        fun read(key: String, r: JsonIn): Boolean {
            when (key) {
                "v" -> v = r.nextInt()
                "id" -> id = r.nextString()
                "name" -> name = r.nextString()
                "fps" -> fps = r.nextInt()
                "w" -> w = r.nextInt()
                "h" -> h = r.nextInt()
                "created" -> created = r.nextLong()
                "modified" -> modified = r.nextLong()
                "type" -> type = r.nextString()
                else -> return false
            }
            return true
        }

        val complete get() = v >= 0 && id != null && name != null && fps >= 0 && w >= 0 && h >= 0 && created >= 0 && modified >= 0 && type != null

        fun build(): ProjectMeta {
            if (v != VERSION) throw IllegalArgumentException("Versão não suportada")
            return ProjectMeta(
                id = id!!, name = name!!, fps = fps, width = w, height = h, createdAt = created, modifiedAt = modified,
                type = try { ProjectType.valueOf(type ?: "TRADITIONAL") } catch (e: Exception) { ProjectType.TRADITIONAL },
            )
        }
    }

    /** Só a identidade do projeto (lista de projetos): pára de ler assim que a tem toda, sem carregar os desenhos. */
    fun decodeMeta(reader: Reader): ProjectMeta? = try {
        val r = JsonIn(reader)
        val m = MetaFields()
        r.beginObject()
        while (r.hasNext()) {
            if (!m.read(r.nextName(), r)) r.skipValue()
            if (m.complete) break
        }
        m.build()
    } catch (e: Exception) {
        null
    }

    fun decodeMeta(text: String): ProjectMeta? = decodeMeta(StringReader(text))

    fun decode(reader: Reader): Pair<ProjectMeta, Project>? = try {
        val r = JsonIn(reader)
        val m = MetaFields()
        var nextId = -1L
        var currentFrame = -1
        var frameIds: List<Long>? = null
        var layers: List<Layer>? = null
        r.beginObject()
        while (r.hasNext()) {
            val key = r.nextName()
            if (m.read(key, r)) continue
            when (key) {
                "nextId" -> nextId = r.nextLong()
                "currentFrame" -> currentFrame = r.nextInt()
                "frameIds" -> {
                    val out = ArrayList<Long>()
                    r.beginArray()
                    while (r.hasNext()) out.add(r.nextLong())
                    r.endArray()
                    frameIds = out
                }
                "layers" -> {
                    val out = ArrayList<Layer>()
                    r.beginArray()
                    while (r.hasNext()) out.add(readLayer(r))
                    r.endArray()
                    layers = out
                }
                else -> r.skipValue()
            }
        }
        r.endObject()
        val meta = m.build()
        val ids = frameIds ?: throw IllegalArgumentException("frameIds em falta")
        val ls = layers ?: throw IllegalArgumentException("layers em falta")
        if (nextId < 0 || currentFrame < 0) throw IllegalArgumentException("projeto incompleto")
        meta to Project(ids, ls, currentFrame.coerceIn(0, ids.lastIndex), nextId)
    } catch (e: Exception) {
        null
    }

    fun decode(text: String): Pair<ProjectMeta, Project>? = decode(StringReader(text))

    private fun readLayer(r: JsonIn): Layer {
        var id = -1L
        var name: String? = null
        var kind: String? = null
        var opacity = 100
        var visible = true
        val drawings = LinkedHashMap<Long, Drawing>()
        val cels = LinkedHashMap<Long, Long>()
        r.beginObject()
        while (r.hasNext()) {
            when (r.nextName()) {
                "id" -> id = r.nextLong()
                "name" -> name = r.nextString()
                "kind" -> kind = r.nextString()
                "opacity" -> opacity = r.nextInt()
                "visible" -> visible = r.nextBoolean()
                "drawings" -> {
                    r.beginArray()
                    while (r.hasNext()) {
                        var did = -1L
                        var strokes: List<BrushStroke> = emptyList()
                        r.beginObject()
                        while (r.hasNext()) {
                            when (r.nextName()) {
                                "id" -> did = r.nextLong()
                                "strokes" -> {
                                    val out = ArrayList<BrushStroke>()
                                    r.beginArray()
                                    while (r.hasNext()) out.add(readStroke(r))
                                    r.endArray()
                                    strokes = out
                                }
                                else -> r.skipValue()
                            }
                        }
                        r.endObject()
                        drawings[did] = Drawing(did, strokes)
                    }
                    r.endArray()
                }
                "cels" -> {
                    r.beginArray()
                    while (r.hasNext()) {
                        r.beginArray()
                        val a = r.nextLong()
                        val b = r.nextLong()
                        r.endArray()
                        cels[a] = b
                    }
                    r.endArray()
                }
                else -> r.skipValue()
            }
        }
        r.endObject()
        return Layer(
            id = id,
            name = name ?: throw IllegalArgumentException("nome da camada em falta"),
            kind = LayerKind.valueOf(kind ?: throw IllegalArgumentException("tipo da camada em falta")),
            opacityPercent = opacity,
            visible = visible,
            drawings = drawings,
            cels = cels,
        )
    }

    private fun readStroke(r: JsonIn): BrushStroke {
        var color = 0
        var width = 0f
        var erase = false
        var taper = 0.6f
        var hardness = 1f
        var brush = ""
        var mode = 0
        var xy = FloatArray(0)
        var pr: FloatArray? = null
        var tm: FloatArray? = null
        var fill: FillRegion? = null
        var image: ImageData? = null
        r.beginObject()
        while (r.hasNext()) {
            when (r.nextName()) {
                "c" -> color = r.nextInt()
                "w" -> width = r.nextFloat()
                "e" -> erase = r.nextBoolean()
                "t" -> taper = r.nextFloat()
                "k" -> hardness = r.nextFloat()
                "b" -> brush = r.nextString()
                "m" -> mode = r.nextInt()
                "p" -> xy = r.nextFloats()
                "q" -> pr = r.nextFloats()
                "tm" -> tm = r.nextFloats()
                "f" -> {
                    var x = 0; var y = 0; var w = 0; var h = 0; var u = 1f
                    var runs: List<Int> = emptyList()
                    r.beginObject()
                    while (r.hasNext()) {
                        when (r.nextName()) {
                            "x" -> x = r.nextInt()
                            "y" -> y = r.nextInt()
                            "w" -> w = r.nextInt()
                            "h" -> h = r.nextInt()
                            "u" -> u = r.nextFloat()
                            "r" -> { val a = r.nextInts(); runs = List(a.size) { a[it] } }
                            else -> r.skipValue()
                        }
                    }
                    r.endObject()
                    fill = FillRegion(x, y, w, h, u, runs)
                }
                "i" -> {
                    var w = 0; var h = 0
                    var png = ByteArray(0)
                    var m = FloatArray(6) { if (it == 0 || it == 3) 1f else 0f }
                    r.beginObject()
                    while (r.hasNext()) {
                        when (r.nextName()) {
                            "w" -> w = r.nextInt()
                            "h" -> h = r.nextInt()
                            "png" -> png = java.util.Base64.getDecoder().decode(r.nextString())
                            "m" -> m = r.nextFloats()
                            else -> r.skipValue()
                        }
                    }
                    r.endObject()
                    image = ImageData(ImageSource(png, w, h), Affine(m[0], m[1], m[2], m[3], m[4], m[5]))
                }
                else -> r.skipValue()
            }
        }
        r.endObject()
        val n = xy.size / 2
        val q = pr
        val t = tm
        val pts = List(n) { k ->
            Point(xy[2 * k], xy[2 * k + 1], if (q != null && k < q.size) q[k] else 1f, if (t != null && k < t.size) t[k] else 0f)
        }
        return BrushStroke(
            points = pts, colorArgb = color, width = width, erase = erase, fill = fill, taper = taper, hardness = hardness,
            brush = brush, mode = mode, image = image,
        )
    }
}
