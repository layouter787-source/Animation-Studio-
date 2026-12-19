package com.animationstudio.data

import com.animationstudio.domain.BrushStroke
import com.animationstudio.domain.Point
import com.animationstudio.domain.Project
import java.io.File
import java.nio.file.Files
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class ProjectDocsTest {
    private fun dir(): File = Files.createTempDirectory("projdocs").toFile()
    private val meta = ProjectMeta("p1", "Animação ç 🙂", 12, 1280, 720, 1000L, 2000L, ProjectType.RIGGED)

    private fun project(frames: Int): Project {
        var p = Project.initial()
        val dl = p.layers[1].id
        for (i in 0 until frames) {
            p = p.addStroke(dl, BrushStroke(List(30) { k -> Point(i * 10f + k, k * 2f, 0.5f, k * 4f) }, 0xFF112233.toInt(), 4f))
            if (i < frames - 1) p = p.addFrameAfterCurrent()
        }
        return p
    }

    private fun strokeCount(p: Project) = p.layers.sumOf { l -> l.drawings.values.sumOf { it.strokes.size } }

    @Test fun roundTripKeepsEverything() {
        val d = dir()
        val docs = ProjectDocs(d)
        val p = project(5)
        docs.save(meta, p)
        val r = ProjectDocs(d).load("p1")!!
        assertEquals(LoadHow.NORMAL, r.how)
        assertEquals(meta, r.meta)
        assertEquals(p.frameCount, r.project.frameCount)
        assertEquals(p.layers.size, r.project.layers.size)
        assertEquals(strokeCount(p), strokeCount(r.project))
        val a = p.layers[1].drawings.values.flatMap { it.strokes }
        val b = r.project.layers[1].drawings.values.flatMap { it.strokes }
        assertEquals(a.map { it.points }.sortedBy { it[0].x }, b.map { it.points }.sortedBy { it[0].x })
        assertEquals(listOf(meta), docs.list())
    }

    @Test fun savingAgainWithoutChangesBarelyGrowsTheFile() {
        val d = dir()
        val docs = ProjectDocs(d)
        val p = project(6)
        docs.save(meta, p)
        val before = docs.fileOf("p1").length()
        docs.save(meta, p)
        docs.save(meta, p)
        assertTrue(docs.fileOf("p1").length() - before < 600)
    }

    @Test fun rendersFramesInTheNativeEngine() {
        val d = dir()
        val docs = ProjectDocs(d)
        val w = 200
        val h = 120
        docs.save(meta.copy(width = w, height = h), project(3))
        docs.load("p1")!!
        val out = IntArray(w * h)
        assertTrue(docs.renderFrame("p1", 0, w, h, out))
        fun near(argb: Int, r: Int, g: Int, b: Int) =
            Math.abs(((argb shr 16) and 255) - r) <= 3 && Math.abs(((argb shr 8) and 255) - g) <= 3 && Math.abs((argb and 255) - b) <= 3
        assertTrue("frame 0 tem o traço", near(out[20 * w + 10], 0x11, 0x22, 0x33))
        assertTrue(near(out[100 * w + 150], 255, 255, 255))
        assertTrue(docs.renderFrame("p1", 1, w, h, out))
        assertTrue("frame 1 já não tem o traço do frame 0", near(out[20 * w + 10], 255, 255, 255))
        assertTrue(!docs.renderFrame("outro", 0, w, h, out))
    }

    @Test fun deleteRemovesAllFiles() {
        val d = dir()
        val docs = ProjectDocs(d)
        docs.save(meta, project(2))
        docs.delete("p1")
        assertTrue(docs.list().isEmpty())
        assertTrue(d.listFiles()!!.none { it.name.startsWith("p1.anp") })
    }

    @Test fun oldJsonConvertsWithoutTouchingTheOriginal() {
        val d = dir()
        val legacy = ProjectFiles(d)
        val p = project(4)
        legacy.save(meta, p)
        val json = File(d, "p1.json")
        val bytes = json.readBytes()
        val docs = ProjectDocs(d)
        val seen = ArrayList<Float>()
        val r = docs.convert("p1", json, docs.fileOf("p1"), meta, { seen.add(it) })
        assertNotNull(r)
        assertEquals(p.frameCount, r!!.project.frameCount)
        assertEquals(strokeCount(p), strokeCount(r.project))
        assertEquals(meta.name, r.meta.name)
        assertTrue(seen.isNotEmpty() && seen.last() == 1f)
        assertTrue(bytes.contentEquals(json.readBytes()))
        // e o ficheiro novo abre sozinho
        assertEquals(strokeCount(p), strokeCount(ProjectDocs(d).load("p1")!!.project))
    }

    @Test fun truncatedJsonStillConvertsWhatItCan() {
        val d = dir()
        ProjectFiles(d).save(meta, project(8))
        val json = File(d, "p1.json")
        json.writeBytes(json.readBytes().let { it.copyOf(it.size * 3 / 5) })
        val docs = ProjectDocs(d)
        val r = docs.convert("p1", json, docs.fileOf("p1"), meta, null)
        assertNotNull(r)
        assertTrue(r!!.project.frameCount >= 2)
    }

    @Test fun garbageIsNotAProject() {
        val d = dir()
        val bad = File(d, "x.json").apply { writeText("isto não é um projeto") }
        val docs = ProjectDocs(d)
        assertNull(docs.convert("x", bad, docs.fileOf("x"), meta.copy(id = "x"), null))
        assertTrue(!docs.has("x"))
    }

    @Test fun importGivesNewIdWhenTakenAndKeepsItOtherwise() {
        val d = dir()
        val docs = ProjectDocs(d)
        docs.save(meta, project(3))
        val outside = dir()
        val copy = docs.fileOf("p1").copyTo(File(outside, "export.animstudio"))
        var n = 0
        val m = docs.importFile(copy, { "novo${++n}" }, { docs.has(it) }, null)
        assertNotNull(m)
        assertTrue(m!!.id != "p1")
        assertEquals(setOf("p1", m.id), docs.list().map { it.id }.toSet())
        assertEquals(3, docs.load(m.id)!!.project.frameCount)
        // noutra pasta, o id original mantém-se
        val other = ProjectDocs(dir())
        val m2 = other.importFile(copy, { "novo" }, { other.has(it) }, null)
        assertEquals("p1", m2!!.id)
    }
}
