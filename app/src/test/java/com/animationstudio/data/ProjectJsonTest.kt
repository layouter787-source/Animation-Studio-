package com.animationstudio.data

import com.animationstudio.domain.BrushStroke
import com.animationstudio.domain.FillRegion
import com.animationstudio.domain.Point
import com.animationstudio.domain.Project
import com.animationstudio.domain.addFill
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Test

class ProjectJsonTest {
    @Test fun roundTripKeepsEverything() {
        var p = Project.initial()
        val sc = p.layers[0].id
        val dl = p.layers[1].id
        val fill = BrushStroke(emptyList(), 0x80336699.toInt(), 0f, fill = FillRegion.encode(booleanArrayOf(true, false, true, true), 2, 2, 3, 4, 1f))
        p = p.addStroke(sc, BrushStroke(listOf(Point(0.1f, 2.5f), Point(100f, 200.25f)), 0xFF112233.toInt(), 3.5f, taper = 0.25f, hardness = 0.5f, brush = "grass", mode = 2))
            .addStroke(dl, BrushStroke(listOf(Point(1f, 1f)), 0x80FF0000.toInt(), 9f, erase = true))
            .addFill(dl, fill)
            .addFrameAfterCurrent()
            .setLayerOpacity(dl, 40)
            .renameLayer(sc, "Fundo")
        val meta = ProjectMeta("id-1", "Teste", 15, 1280, 720, 1000L, 2000L)
        val decoded = ProjectJson.decode(ProjectJson.encode(meta, p))
        assertNotNull(decoded)
        assertEquals(meta, decoded!!.first)
        assertEquals(p, decoded.second)
    }

    @Test fun corruptOrUnknownVersionReturnsNull() {
        assertNull(ProjectJson.decode("{not json"))
        assertNull(ProjectJson.decode("{\"v\":2}"))
        assertNull(ProjectJson.decodeMeta(""))
    }

    @Test fun numbersAreShortNotSeventeenDigits() {
        var p = Project.initial()
        val dl = p.layers[1].id
        p = p.addStroke(dl, BrushStroke(listOf(Point(0.1f, 2.5f), Point(123.456f, 7.7f)), 0xFF000000.toInt(), 3.3f))
        val text = ProjectJson.encode(ProjectMeta("a", "b", 12, 100, 100, 1L, 2L), p)
        assert(text.contains("0.1,2.5,123.456,7.7")) { text }
        assertEquals(p, ProjectJson.decode(text)!!.second)
    }

    @Test fun oldFilesWithArbitraryKeyOrderStillOpen() {
        // Como o org.json antigo escrevia: chaves por ordem qualquer e números de 17 dígitos.
        val old = """{"layers":[{"visible":true,"opacity":100,"kind":"SCENERY","name":"Fundo","cels":[[1,10]],"drawings":[{"strokes":[],"id":10}],"id":5},""" +
            """{"id":6,"name":"D","kind":"DRAWING","opacity":100,"visible":true,"drawings":[{"id":11,"strokes":[{"w":2.0,"c":-15654349,"p":[1.0,2.5,3.0000001192092896,4.0],"e":false}]}],"cels":[[1,11]]}],""" +
            """"currentFrame":0,"frameIds":[1],"nextId":20,"type":"RIGGED","modified":6,"created":5,"h":480,"w":640,"fps":24,"name":"Antigo","id":"id-9","v":1}"""
        val d = ProjectJson.decode(old)
        assertNotNull(d)
        assertEquals(ProjectMeta("id-9", "Antigo", 24, 640, 480, 5L, 6L, ProjectType.RIGGED), d!!.first)
        assertEquals(20L, d.second.nextId)
        assertEquals(2, d.second.layers.size)
        val st = d.second.layers[1].drawings[11L]!!.strokes[0]
        assertEquals(listOf(Point(1f, 2.5f), Point(3.0000002f, 4f)), st.points)
        assertEquals(d.first, ProjectJson.decodeMeta(old))
    }

    @Test fun metaOnlyReadStopsEarlyAndSurvivesGarbageAfter() {
        val meta = ProjectMeta("m", "Nome \"com\" aspas\n e é", 8, 10, 20, 3L, 4L)
        val text = ProjectJson.encode(meta, Project.initial())
        assertEquals(meta, ProjectJson.decodeMeta(text))
        assertEquals(meta, ProjectJson.decodeMeta(text.substring(0, text.indexOf("\"nextId\"")) + "garbage"))
    }

    @Test fun imageSurvivesBase64Streaming() {
        var p = Project.initial()
        val dl = p.layers[1].id
        val png = ByteArray(200_001) { (it * 31 + 7).toByte() }
        val im = com.animationstudio.domain.ImageData(com.animationstudio.domain.ImageSource(png, 10, 20), com.animationstudio.domain.Affine(1f, 0f, 0f, 1f, 5.5f, 6.5f))
        p = p.addStroke(dl, BrushStroke(emptyList(), 0, 0f, image = im))
        val d = ProjectJson.decode(ProjectJson.encode(ProjectMeta("i", "i", 1, 1, 1, 0L, 0L), p))!!
        assertEquals(p, d.second)
    }
}
