package com.animationstudio.data

import com.animationstudio.domain.CameraKey
import com.animationstudio.domain.CameraShake
import com.animationstudio.domain.CameraTrack
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class CameraJsonTest {
    @Test fun roundTrip() {
        val t = CameraTrack(mapOf(2L to CameraKey(10.5f, 20f, 1.5f, 0.25f), 5L to CameraKey(0f, 1f, 2f, -1f)))
        assertEquals(t, CameraJson.decode(CameraJson.encode(t)))
        assertEquals(CameraTrack(), CameraJson.decode(CameraJson.encode(CameraTrack())))
        assertNull(CameraJson.decode("{não é json"))
    }

    @Test fun roundTripNewFields() {
        val k = CameraKey(1f, 2f, 3f, 0.5f, ease = 5, bx1 = 0.1f, by1 = 0.2f, bx2 = 0.3f, by2 = 0.9f, turns = -2, smooth = true)
        val t = CameraTrack(mapOf(4L to k), listOf(CameraShake(4L, 9L, 8f, 0.01f, 0.4f, 7f, 2f, 5f)))
        assertEquals(t, CameraJson.decode(CameraJson.encode(t)))
    }

    @Test fun oldFilesStillOpen() {
        val old = """{"cam":[{"f":3,"x":10.0,"y":20.0,"z":1.5,"r":0.25}]}"""
        assertEquals(CameraTrack(mapOf(3L to CameraKey(10f, 20f, 1.5f, 0.25f))), CameraJson.decode(old))
    }
}
