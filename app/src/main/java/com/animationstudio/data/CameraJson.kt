package com.animationstudio.data

import com.animationstudio.domain.CameraChannel
import com.animationstudio.domain.CameraKey
import com.animationstudio.domain.CameraShake
import com.animationstudio.domain.CameraTrack
import org.json.JSONArray
import org.json.JSONObject

/**
 * Keyframes e tremores da câmera num ficheiro à parte (não altera o formato do projeto).
 * Ficheiros antigos (só f, x, y, z, r) continuam a abrir: os campos novos têm valores por omissão.
 */
object CameraJson {
    fun encode(t: CameraTrack): String {
        val root = JSONObject()
        val cam = JSONArray()
        for ((id, k) in t.keys) {
            val o = JSONObject()
            o.put("f", id)
            o.put("x", k.cx.toDouble())
            o.put("y", k.cy.toDouble())
            o.put("z", k.zoom.toDouble())
            o.put("r", k.rotation.toDouble())
            o.put("e", k.ease)
            o.put("b", JSONArray(listOf(k.bx1.toDouble(), k.by1.toDouble(), k.bx2.toDouble(), k.by2.toDouble())))
            o.put("t", k.turns)
            o.put("s", k.smooth)
            if (k.channels != CameraChannel.ALL) o.put("ch", k.channels)
            if (k.cycle) o.put("cy", true)
            cam.put(o)
        }
        root.put("cam", cam)
        val sh = JSONArray()
        for (s in t.shakes) {
            val o = JSONObject()
            o.put("a", s.startId)
            o.put("b", s.endId)
            o.put("p", s.posAmp.toDouble())
            o.put("r", s.rotAmp.toDouble())
            o.put("q", s.freq.toDouble())
            o.put("d", s.seed.toDouble())
            o.put("i", s.fadeIn.toDouble())
            o.put("o", s.fadeOut.toDouble())
            sh.put(o)
        }
        root.put("shk", sh)
        return root.toString()
    }

    fun decode(text: String): CameraTrack? = try {
        val root = JSONObject(text)
        val ca = root.getJSONArray("cam")
        val keys = LinkedHashMap<Long, CameraKey>()
        for (i in 0 until ca.length()) {
            val o = ca.getJSONObject(i)
            val b = o.optJSONArray("b")
            val d = CameraKey(0f, 0f, 1f, 0f)
            keys[o.getLong("f")] = CameraKey(
                o.getDouble("x").toFloat(), o.getDouble("y").toFloat(), o.getDouble("z").toFloat(),
                o.getDouble("r").toFloat(),
                ease = o.optInt("e", d.ease),
                bx1 = b?.optDouble(0, d.bx1.toDouble())?.toFloat() ?: d.bx1,
                by1 = b?.optDouble(1, d.by1.toDouble())?.toFloat() ?: d.by1,
                bx2 = b?.optDouble(2, d.bx2.toDouble())?.toFloat() ?: d.bx2,
                by2 = b?.optDouble(3, d.by2.toDouble())?.toFloat() ?: d.by2,
                turns = o.optInt("t", 0),
                smooth = o.optBoolean("s", false),
                channels = o.optInt("ch", CameraChannel.ALL).and(CameraChannel.ALL).let { if (it == 0) CameraChannel.ALL else it },
                cycle = o.optBoolean("cy", false),
            )
        }
        val shakes = ArrayList<CameraShake>()
        val sa = root.optJSONArray("shk")
        if (sa != null) {
            for (i in 0 until sa.length()) {
                val o = sa.getJSONObject(i)
                shakes.add(
                    CameraShake(
                        o.getLong("a"), o.getLong("b"), o.getDouble("p").toFloat(), o.getDouble("r").toFloat(),
                        o.optDouble("q", 0.3).toFloat(), o.optDouble("d", 1.0).toFloat(),
                        o.optDouble("i", 3.0).toFloat(), o.optDouble("o", 3.0).toFloat(),
                    ),
                )
            }
        }
        CameraTrack(keys, shakes)
    } catch (e: Exception) {
        null
    }
}
