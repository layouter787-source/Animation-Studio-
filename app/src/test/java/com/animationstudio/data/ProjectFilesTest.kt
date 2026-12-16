package com.animationstudio.data

import com.animationstudio.domain.BrushStroke
import com.animationstudio.domain.Point
import com.animationstudio.domain.Project
import java.io.File
import java.nio.file.Files
import java.util.concurrent.CountDownLatch
import java.util.concurrent.Executors
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class ProjectFilesTest {
    private fun dir(): File = Files.createTempDirectory("projfiles").toFile()
    private val meta = ProjectMeta("p1", "Animação", 12, 1280, 720, 1000L, 2000L)

    private fun project(frames: Int): Project {
        var p = Project.initial()
        val dl = p.layers[1].id
        for (i in 0 until frames) {
            p = p.addStroke(dl, BrushStroke(List(30) { k -> Point(i * 10f + k, k * 2f, 0.5f, k * 4f) }, 0xFF112233.toInt(), 4f))
            if (i < frames - 1) p = p.addFrameAfterCurrent()
        }
        return p
    }

    @Test fun savesAndLoadsNormally() {
        val f = ProjectFiles(dir())
        val p = project(5)
        f.save(meta, p)
        val r = f.load("p1")!!
        assertEquals(LoadHow.NORMAL, r.how)
        assertEquals(p, r.project)
        assertEquals(listOf("p1"), f.list().map { it.id })
    }

    @Test fun manySimultaneousSavesAlwaysLeaveAValidFile() {
        val f = ProjectFiles(dir(), backupEveryMs = 0L)
        val ps = (1..6).map { project(it) }
        val pool = Executors.newFixedThreadPool(6)
        val go = CountDownLatch(1)
        val jobs = (0 until 30).map { i -> pool.submit { go.await(); f.save(meta.copy(modifiedAt = 3000L + i), ps[i % 6]) } }
        go.countDown()
        jobs.forEach { it.get() }
        pool.shutdown()
        val r = f.load("p1")!!
        assertEquals(LoadHow.NORMAL, r.how)
        assertTrue(r.project.frameCount in 1..6)
    }

    @Test fun truncatedFileFallsBackToBackupThenRecovers() {
        val d = dir()
        val f = ProjectFiles(d, backupEveryMs = 0L)
        val old = project(3)
        f.save(meta, old)
        f.save(meta.copy(modifiedAt = 5000L), project(8))   // a anterior passa a .bak
        val main = File(d, "p1.json")
        val bytes = main.readBytes()
        main.writeBytes(bytes.copyOf(bytes.size * 3 / 5))   // cortado a meio
        val r = f.load("p1")!!
        assertEquals(LoadHow.FROM_BACKUP, r.how)
        assertEquals(old, r.project)
        assertTrue(File(d, "p1.corrupt").exists())          // o original estragado fica guardado
        // sem cópia de segurança: recupera o que der do ficheiro cortado
        File(d, "p1.bak").delete()
        val r2 = f.load("p1")!!
        assertEquals(LoadHow.RECOVERED, r2.how)
        assertTrue("frames ${r2.project.frameCount}", r2.project.frameCount >= 2)
        assertEquals("Animação", r2.meta.name)
        assertEquals(1280, r2.meta.width)
    }

    @Test fun recoversFromGarbageMixedIntoTheFile() {
        val d = dir()
        val f = ProjectFiles(d)
        f.save(meta, project(6))
        val main = File(d, "p1.json")
        val t = main.readText()
        main.writeText(t.substring(0, t.length * 7 / 10) + "}}]]\"@@@" + t.substring(t.length * 8 / 10))
        File(d, "p1.bak").delete()
        val r = f.load("p1")!!
        assertEquals(LoadHow.RECOVERED, r.how)
        assertTrue(r.project.frameCount >= 2)
    }

    @Test fun oldTempFileWithACompleteSaveIsUsed() {
        val d = dir()
        val f = ProjectFiles(d)
        val p = project(4)
        f.save(meta, p)
        File(d, "p1.json").copyTo(File(d, "p1.json.tmp"))     // gravação antiga completa que não chegou a substituir
        File(d, "p1.json").writeText("lixo{")
        val r = f.load("p1")!!
        assertEquals(LoadHow.FROM_BACKUP, r.how)
        assertEquals(p, r.project)
    }

    @Test fun hopelessFileReturnsNullAndIsNeverDeleted() {
        val d = dir()
        val f = ProjectFiles(d)
        File(d, "p1.json").writeText("isto não é um projeto")
        assertNull(f.load("p1"))
        assertTrue(File(d, "p1.json").exists())
    }

    @Test fun importGivesNewIdWhenItExistsAndRejectsGarbage() {
        val d = dir()
        val outside = dir()
        val f = ProjectFiles(d)
        f.save(meta, project(3))
        val copy = File(outside, "export.json")
        File(d, "p1.json").copyTo(copy)
        var n = 0
        val seen = ArrayList<Float>()
        val m = f.import(copy, { seen.add(it) }) { "novo${++n}" }
        assertTrue(seen.isNotEmpty() && seen.last() > 0.95f && seen.zipWithNext().all { (a, b) -> b >= a })
        assertNotNull(m)
        assertTrue(m!!.id != "p1")
        assertEquals(setOf("p1", m.id), f.list().map { it.id }.toSet())
        assertEquals(3, f.load(m.id)!!.project.frameCount)
        val bad = File(outside, "bad.json")
        bad.writeText("nada")
        assertNull(f.import(bad) { "x" })
        assertEquals(2, f.list().size)
    }
}
