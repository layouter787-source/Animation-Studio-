package com.animationstudio.data

import android.content.Context
import android.graphics.Bitmap
import com.animationstudio.domain.CameraTrack
import com.animationstudio.domain.Project
import java.io.File
import java.util.UUID
import java.io.FileOutputStream
import java.nio.file.Files
import java.nio.file.StandardCopyOption

/**
 * Guarda cada projeto em filesDir/projects/<id>.anp (diário binário do motor C++, ver [ProjectDocs]) + miniatura <id>.png, câmara
 * <id>.camera e rig <id>.rig. Os projetos antigos (<id>.json) continuam a abrir: na primeira abertura são convertidos para .anp
 * pelo motor C++ e o .json fica onde está, como cópia de segurança.
 */
class ProjectStore(context: Context) {
    private val dir = File(context.filesDir, "projects").apply { mkdirs() }

    /** Projetos antigos em JSON (só leitura/migração; já não se escreve neste formato). */
    private val files = ProjectFiles(dir)

    private val docs = ProjectDocs(dir)

    private fun cameraFile(id: String) = File(dir, "$id.camera")

    fun thumbnailFile(id: String) = File(dir, "$id.png")

    /** Todos os projetos, o mais recente primeiro. Se existem nos dois formatos, vale o novo. */
    fun list(): List<ProjectMeta> {
        val byId = LinkedHashMap<String, ProjectMeta>()
        for (m in files.list()) byId[m.id] = m
        for (m in docs.list()) byId[m.id] = m
        return byId.values.sortedByDescending { it.modifiedAt }
    }

    /** Abre o projeto: o ficheiro, a cópia de segurança ou, se estiver estragado, o que se conseguir recuperar. */
    fun load(id: String, onProgress: ((Float) -> Unit)? = null): LoadResult? = try {
        loadAny(id, onProgress)
    } catch (e: Exception) {
        null
    }

    private fun loadAny(id: String, onProgress: ((Float) -> Unit)?): LoadResult? {
        docs.load(id)?.let { return it }
        val legacy = files.fileOf(id)
        if (!legacy.isFile && !docs.has(id)) return null
        // O ficheiro novo não abre e não há cópia: tenta a partir do JSON antigo, se ainda existir.
        if (!legacy.isFile) return null
        val now = System.currentTimeMillis()
        val fallback = ProjectMeta(id, "Projeto", 12, 1280, 720, now, now)
        val converted = docs.convert(id, legacy, docs.fileOf(id), fallback, onProgress)
        if (converted != null && converted.how == LoadHow.NORMAL) return converted
        // O C++ só aproveitou parte (ou nada): a cadeia antiga (ficheiro, temporário, cópia) pode ter uma versão inteira.
        val old = try { files.load(id, onProgress) } catch (e: Exception) { null }
        if (old != null && (old.how != LoadHow.RECOVERED || converted == null)) {
            docs.delete(id)
            docs.save(old.meta, old.project)
            return old
        }
        return converted
    }

    fun save(meta: ProjectMeta, project: Project) = docs.save(meta, project)

    /** O ficheiro do projeto tal como está (para guardar/partilhar, mesmo que não abra). */
    fun projectFile(id: String): File = if (docs.has(id)) docs.fileOf(id) else files.fileOf(id)

    /** Importa um ficheiro de projeto de fora (novo ou antigo); a identidade do importado, ou null se não é válido. */
    fun importFile(source: File, onProgress: ((Float) -> Unit)? = null): ProjectMeta? =
        docs.importFile(source, { UUID.randomUUID().toString() }, { docs.has(it) || files.fileOf(it).isFile }, onProgress)
            ?: files.import(source, onProgress) { UUID.randomUUID().toString() }

    /** Keyframes da câmara (vazio se não existir ou estiver corrompido). */
    fun loadCamera(id: String): CameraTrack = try {
        val f = cameraFile(id)
        if (f.exists()) CameraJson.decode(f.readText()) ?: CameraTrack() else CameraTrack()
    } catch (e: Exception) {
        CameraTrack()
    }

    fun saveCamera(id: String, track: CameraTrack) {
        val tmp = File(dir, "$id.camera.tmp")
        tmp.writeText(CameraJson.encode(track))
        Files.move(tmp.toPath(), cameraFile(id).toPath(), StandardCopyOption.REPLACE_EXISTING, StandardCopyOption.ATOMIC_MOVE)
    }

    private fun rigFile(id: String) = File(dir, "$id.rig")

    /** Ossos e keyframes de cada layer (texto do motor C++), por id de layer. Vazio se não existir ou estiver corrompido. */
    fun loadRig(id: String): Map<Long, String> = try {
        val f = rigFile(id)
        if (!f.exists()) emptyMap() else {
            val o = org.json.JSONObject(f.readText())
            val out = LinkedHashMap<Long, String>()
            for (k in o.keys()) out[k.toLong()] = o.getString(k)
            out
        }
    } catch (e: Exception) {
        emptyMap()
    }

    fun saveRig(id: String, rigs: Map<Long, String>) {
        if (rigs.isEmpty() && !rigFile(id).exists()) return
        val o = org.json.JSONObject()
        for ((k, v) in rigs) o.put(k.toString(), v)
        val tmp = File(dir, "$id.rig.tmp")
        tmp.writeText(o.toString())
        Files.move(tmp.toPath(), rigFile(id).toPath(), StandardCopyOption.REPLACE_EXISTING, StandardCopyOption.ATOMIC_MOVE)
    }

    fun saveThumbnail(id: String, bitmap: Bitmap) {
        val tmp = File(dir, "$id.png.tmp")
        FileOutputStream(tmp).use { bitmap.compress(Bitmap.CompressFormat.PNG, 90, it) }
        Files.move(tmp.toPath(), thumbnailFile(id).toPath(), StandardCopyOption.REPLACE_EXISTING, StandardCopyOption.ATOMIC_MOVE)
    }

    fun delete(id: String) {
        docs.delete(id)
        files.delete(id)
        thumbnailFile(id).delete()
        cameraFile(id).delete()
        rigFile(id).delete()
    }
}
