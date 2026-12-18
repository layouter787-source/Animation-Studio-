package com.animationstudio.ui

import android.content.ContentValues
import android.content.Context
import android.net.Uri
import android.os.Build
import android.provider.MediaStore
import com.animationstudio.data.ProjectMeta
import com.animationstudio.data.ProjectStore
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import java.io.File

/**
 * O que se faz a um projeto da lista sem o abrir no editor: vídeo (guardar na galeria, partilhar), ficheiro do projeto
 * (guardar, partilhar, importar). Cada tarefa longa mostra o progresso em [TaskProgress] e pode ser cancelada.
 */
internal object ProjectActions {
    private suspend fun exportInto(context: Context, store: ProjectStore, meta: ProjectMeta, uri: Uri, progress: TaskProgress): Boolean {
        progress.start("A abrir o projeto…")
        val loaded = withContext(Dispatchers.IO) { store.load(meta.id) { progress.update(it) } } ?: return false
        val camera = withContext(Dispatchers.IO) { store.loadCamera(meta.id) }
        progress.start("A exportar o vídeo…")
        return VideoExporter.export(context, uri, loaded.project, camera, loaded.meta.fps, loaded.meta.width, loaded.meta.height) { done, total ->
            progress.update(done, total, "Frame")
        }
    }

    /** Vídeo MP4 para a galeria (pasta Filmes/AnimationStudio), sem perguntar onde. Só a partir do Android 10; antes usa-se o seletor de ficheiros. */
    suspend fun saveVideoToGallery(context: Context, store: ProjectStore, meta: ProjectMeta, progress: TaskProgress): Boolean {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.Q) return false
        val resolver = context.contentResolver
        val values = ContentValues().apply {
            put(MediaStore.Video.Media.DISPLAY_NAME, Sharing.safeName(meta.name) + ".mp4")
            put(MediaStore.Video.Media.MIME_TYPE, "video/mp4")
            put(MediaStore.Video.Media.RELATIVE_PATH, "Movies/AnimationStudio")
            put(MediaStore.Video.Media.IS_PENDING, 1)
        }
        val uri = resolver.insert(MediaStore.Video.Media.EXTERNAL_CONTENT_URI, values) ?: return false
        var ok = false
        try {
            ok = exportInto(context, store, meta, uri, progress)
        } finally {
            if (ok) {
                val done = ContentValues().apply { put(MediaStore.Video.Media.IS_PENDING, 0) }
                resolver.update(uri, done, null, null)
            } else {
                try { resolver.delete(uri, null, null) } catch (e: Exception) { }
            }
        }
        return ok
    }

    /** Vídeo MP4 num sítio escolhido pelo utilizador (Android 9 e anteriores, ou quem prefere escolher). */
    suspend fun saveVideoTo(context: Context, store: ProjectStore, meta: ProjectMeta, uri: Uri, progress: TaskProgress): Boolean =
        exportInto(context, store, meta, uri, progress)

    /** Faz o vídeo num ficheiro temporário e abre a partilha do telemóvel. */
    suspend fun shareVideo(context: Context, store: ProjectStore, meta: ProjectMeta, progress: TaskProgress): Boolean {
        val file = withContext(Dispatchers.IO) { File(Sharing.freshDir(context), Sharing.safeName(meta.name) + ".mp4") }
        val ok = exportInto(context, store, meta, Uri.fromFile(file), progress)
        if (ok) Sharing.send(context, file, "video/mp4", "Partilhar vídeo")
        return ok
    }

    /** Fim do nome do ficheiro de projeto: .animstudio (formato novo) ou .animstudio.json (projeto antigo ainda não convertido). */
    fun fileSuffix(store: ProjectStore, meta: ProjectMeta): String =
        if (store.projectFile(meta.id).name.endsWith(".json")) ".animstudio.json" else ".animstudio"

    /** Copia o ficheiro do projeto tal como está (mesmo que não abra) para o sítio escolhido. */
    suspend fun saveProjectFile(context: Context, store: ProjectStore, meta: ProjectMeta, uri: Uri): Boolean = withContext(Dispatchers.IO) {
        try {
            val src = store.projectFile(meta.id)
            if (!src.isFile) return@withContext false
            val out = context.contentResolver.openOutputStream(uri) ?: return@withContext false
            out.use { o -> src.inputStream().use { it.copyTo(o) } }
            true
        } catch (e: CancellationException) {
            throw e
        } catch (e: Exception) {
            false
        }
    }

    suspend fun shareProjectFile(context: Context, store: ProjectStore, meta: ProjectMeta): Boolean {
        val file = withContext(Dispatchers.IO) {
            try {
                val src = store.projectFile(meta.id)
                if (!src.isFile) null else src.copyTo(File(Sharing.freshDir(context), Sharing.safeName(meta.name) + fileSuffix(store, meta)), overwrite = true)
            } catch (e: Exception) {
                null
            }
        } ?: return false
        Sharing.send(context, file, "application/octet-stream", "Partilhar projeto")
        return true
    }

    /** Importa um ficheiro de projeto (guardado ou partilhado): copia, lê com percentagem e põe na lista. */
    suspend fun importProject(context: Context, store: ProjectStore, uri: Uri, progress: TaskProgress): ProjectMeta? {
        progress.start("A importar o projeto…")
        return withContext(Dispatchers.IO) {
            val tmp = File(Sharing.freshDir(context), "import.bin")
            try {
                val total = try {
                    context.contentResolver.openAssetFileDescriptor(uri, "r")?.use { it.length } ?: -1L
                } catch (e: Exception) { -1L }
                context.contentResolver.openInputStream(uri)?.use { input ->
                    tmp.outputStream().use { out ->
                        val buf = ByteArray(1 shl 16)
                        var copied = 0L
                        while (true) {
                            val n = input.read(buf)
                            if (n < 0) break
                            out.write(buf, 0, n)
                            copied += n
                            if (total > 0) progress.update(copied.toFloat() / total * 0.3f, "A copiar")
                        }
                    }
                } ?: return@withContext null
                store.importFile(tmp) { progress.update(0.3f + it * 0.65f, "A ler o projeto") }
            } catch (e: CancellationException) {
                throw e
            } catch (e: Exception) {
                null
            } finally {
                tmp.delete()
            }
        }
    }
}
