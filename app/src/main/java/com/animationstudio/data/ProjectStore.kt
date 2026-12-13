package com.animationstudio.data

import android.content.Context
import android.graphics.Bitmap
import com.animationstudio.domain.CameraTrack
import com.animationstudio.domain.Project
import java.io.File
import java.io.FileOutputStream
import java.nio.file.Files
import java.nio.file.StandardCopyOption

/** Guarda cada projeto em filesDir/projects/<id>.json (+ miniatura <id>.png, câmara <id>.camera) com escrita atómica. */
class ProjectStore(context: Context) {
    private val dir = File(context.filesDir, "projects").apply { mkdirs() }

    private fun fileOf(id: String) = File(dir, "$id.json")

    private fun cameraFile(id: String) = File(dir, "$id.camera")

    fun thumbnailFile(id: String) = File(dir, "$id.png")

    fun list(): List<ProjectMeta> =
        (dir.listFiles { f -> f.extension == "json" } ?: emptyArray())
            .mapNotNull { f -> try { f.bufferedReader().use { ProjectJson.decodeMeta(it) } } catch (e: Exception) { null } }
            .sortedByDescending { it.modifiedAt }

    fun load(id: String): Pair<ProjectMeta, Project>? = try {
        fileOf(id).bufferedReader().use { ProjectJson.decode(it) }
    } catch (e: Exception) {
        null
    }

    fun save(meta: ProjectMeta, project: Project) {
        val target = fileOf(meta.id)
        val tmp = File(dir, "${meta.id}.json.tmp")
        tmp.bufferedWriter(Charsets.UTF_8, 1 shl 16).use { ProjectJson.write(it, meta, project) }
        Files.move(tmp.toPath(), target.toPath(), StandardCopyOption.REPLACE_EXISTING, StandardCopyOption.ATOMIC_MOVE)
    }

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
        fileOf(id).delete()
        thumbnailFile(id).delete()
        cameraFile(id).delete()
        rigFile(id).delete()
    }
}
