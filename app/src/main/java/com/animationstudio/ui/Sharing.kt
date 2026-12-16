package com.animationstudio.ui

import android.content.Context
import android.content.Intent
import android.net.Uri
import androidx.core.content.FileProvider
import java.io.File

/** Partilha de ficheiros (vídeo, projeto) por qualquer app, através de uma pasta temporária em cache/share. */
internal object Sharing {
    fun safeName(name: String): String = name.replace(Regex("[^A-Za-z0-9_-]"), "_").ifBlank { "animacao" }

    /** Pasta temporária limpa (os ficheiros de partilhas anteriores apagam-se aqui). */
    fun freshDir(context: Context): File {
        val dir = File(context.cacheDir, "share")
        dir.listFiles()?.forEach { try { it.delete() } catch (e: Exception) { } }
        dir.mkdirs()
        return dir
    }

    fun uriOf(context: Context, file: File): Uri = FileProvider.getUriForFile(context, context.packageName + ".files", file)

    fun send(context: Context, file: File, mime: String, title: String) {
        val intent = Intent(Intent.ACTION_SEND).apply {
            type = mime
            putExtra(Intent.EXTRA_STREAM, uriOf(context, file))
            addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
        }
        context.startActivity(Intent.createChooser(intent, title).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
    }
}
