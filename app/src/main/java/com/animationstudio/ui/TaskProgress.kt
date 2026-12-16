package com.animationstudio.ui

import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.Stable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.Job

/**
 * Estado de uma tarefa longa (importar vídeo, exportar, abrir ou importar um projeto): título, percentagem e cancelar.
 * Escreve-se a partir de qualquer thread; [TaskProgressDialog] mostra-o.
 */
@Stable
class TaskProgress {
    var active by mutableStateOf(false)
        private set
    var title by mutableStateOf("")
        private set
    /** 0..1; negativo = sem percentagem (indeterminado). */
    var fraction by mutableFloatStateOf(-1f)
        private set
    var detail by mutableStateOf("")
        private set
    private var job: Job? = null

    fun start(title: String, job: Job? = null) {
        this.job = job ?: this.job
        this.title = title
        fraction = -1f
        detail = ""
        active = true
    }

    fun attach(job: Job?) { this.job = job }

    fun update(fraction: Float, detail: String = "") {
        this.fraction = fraction.coerceIn(0f, 1f)
        this.detail = detail
    }

    fun update(done: Int, total: Int, what: String) {
        update(if (total > 0) done.toFloat() / total else 0f, "$what $done / $total")
    }

    fun cancel() {
        job?.cancel()
        finish()
    }

    fun finish() {
        active = false
        job = null
    }
}

/** Diálogo com a barra e a percentagem da tarefa; botão para cancelar. */
@Composable
fun TaskProgressDialog(p: TaskProgress) {
    if (!p.active) return
    AlertDialog(
        onDismissRequest = {},
        containerColor = StudioColors.Surface,
        title = { Text(p.title, style = StudioType.Title) },
        text = {
            Column {
                val f = p.fraction
                if (f < 0f) LinearProgressIndicator(modifier = Modifier.fillMaxWidth())
                else LinearProgressIndicator(progress = { f }, modifier = Modifier.fillMaxWidth())
                Spacer(Modifier.height(10.dp))
                Text(
                    if (f < 0f) p.detail else "${(f * 100f).toInt()}%" + if (p.detail.isNotEmpty()) "   ·   ${p.detail}" else "",
                    style = StudioType.Body,
                )
            }
        },
        confirmButton = {},
        dismissButton = { TextButton(onClick = { p.cancel() }) { Text("Cancelar", style = StudioType.Label) } },
    )
}
