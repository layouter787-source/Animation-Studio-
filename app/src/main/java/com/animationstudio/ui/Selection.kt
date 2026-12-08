package com.animationstudio.ui

import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import com.animationstudio.domain.BrushStroke
import com.animationstudio.domain.NativeSelect
import com.animationstudio.domain.Lasso
import com.animationstudio.domain.Point
import com.animationstudio.domain.Project
import com.animationstudio.domain.SelOp

/** Forma da seleção: laço livre, retângulo, elipse ou varinha mágica (toque numa cor). */
internal enum class SelMode { LASSO, RECT, ELLIPSE, WAND }

/**
 * Seleção por máscara (a lógica está em C++, ver studio_select.hpp). Primeiro a máscara existe só como contorno ("formigas");
 * levá-la (tocar dentro dela) passa-a a imagem flutuante, que se move, roda, amplia, copia ou deforma.
 * Várias formas juntam-se com [op] (nova, somar, subtrair) enquanto a máscara não é levantada.
 * Os métodos pesados correm fora da thread principal; o estado é de Compose.
 */
internal class SelectionState {
    var mode by mutableStateOf(SelMode.LASSO)
    var op by mutableIntStateOf(SelOp.REPLACE)
    var tol by mutableIntStateOf(32)
    var contiguous by mutableStateOf(true)

    /** Máscara atual (null = não há seleção por máscara), grelha mw·mh com células de 1/mk de unidade da folha. */
    var mask by mutableStateOf<ByteArray?>(null)
        private set
    var outline by mutableStateOf(FloatArray(0))
        private set
    var mw = 0
        private set
    var mh = 0
        private set
    var mk = 1
        private set
    /** Polígono original da seleção vetorial; permite renderizar o recorte à resolução do zoom, sem herdar a grelha da folha inteira. */
    var vectorPolygon by mutableStateOf<List<Point>?>(null)
        private set
    var vectorOutline by mutableStateOf(FloatArray(0))
        private set

    fun clear() {
        mask = null
        outline = FloatArray(0)
        vectorPolygon = null
        vectorOutline = FloatArray(0)
    }

    /** Resolução da máscara acompanha o zoom, limitada pelo orçamento de memória do motor. */
    fun gridK(sw: Int, sh: Int, zoom: Float): Int = Lasso.supersample(sw, sh, zoom)

    fun contains(p: Point): Boolean {
        val m = mask ?: return false
        val cx = (p.x * mk).toInt()
        val cy = (p.y * mk).toInt()
        if (p.x < 0f || p.y < 0f || cx >= mw || cy >= mh) return false
        return m[cy * mw + cx].toInt() != 0
    }

    private fun store(m: ByteArray, w: Int, h: Int, k: Int): Boolean {
        val b = NativeSelect.nBounds(m, w, h)
        if (b[4] == 0) { clear(); return false }
        val ol = NativeSelect.nOutline(m, w, h, k)
        mw = w; mh = h; mk = k
        outline = ol
        mask = m
        return true
    }

    /** Junta [fresh] (grelha w·h) à máscara atual conforme [op]; false se não sobra nada. */
    private fun commit(fresh: ByteArray, w: Int, h: Int, k: Int): Boolean {
        val cur = mask
        val same = cur != null && mw == w && mh == h && mk == k
        if (op == SelOp.SUBTRACT && !same) return false
        val combined = if (!same || op == SelOp.REPLACE) fresh else NativeSelect.nCombine(cur!!, fresh, w * h, op)
        return store(combined, w, h, k)
    }

    /** Nova forma: laço (todos os pontos), retângulo ou elipse (primeiro e último ponto). */
    fun applyShape(sw: Int, sh: Int, pts: List<Point>, zoom: Float = 1f): Boolean {
        val k = gridK(sw, sh, zoom)
        val w = sw * k
        val h = sh * k
        val polygon = when (mode) {
            SelMode.LASSO -> {
                if (pts.size < 3) return false
                pts
            }
            SelMode.RECT -> {
                if (pts.size < 2) return false
                Lasso.rectangle(pts.first(), pts.last())
            }
            SelMode.ELLIPSE -> {
                if (pts.size < 2) return false
                Lasso.ellipse(pts.first(), pts.last(), 96)
            }
            SelMode.WAND -> return false
        }
        val xy = FloatArray(polygon.size * 2)
        for (i in polygon.indices) { xy[2 * i] = polygon[i].x; xy[2 * i + 1] = polygon[i].y }
        val fresh = NativeSelect.nPolygon(w, h, k, xy, polygon.size)
        val ok = commit(fresh, w, h, k)
        if (ok && op == SelOp.REPLACE) {
            vectorPolygon = polygon
            vectorOutline = FloatArray(polygon.size * 4).also { out ->
                for (i in polygon.indices) {
                    val j = (i + 1) % polygon.size
                    out[i * 4] = polygon[i].x; out[i * 4 + 1] = polygon[i].y
                    out[i * 4 + 2] = polygon[j].x; out[i * 4 + 3] = polygon[j].y
                }
            }
        } else {
            vectorPolygon = null
            vectorOutline = FloatArray(0)
        }
        return ok
    }

    /** Varinha mágica: seleciona a cor tocada, tal como está desenhada na camada [layerId] do frame atual. */
    fun applyWand(project: Project, layerId: Long, sw: Int, sh: Int, p: Point, zoom: Float = 1f): Boolean {
        val k = gridK(sw, sh, zoom)
        val w = sw * k
        val h = sh * k
        val px = renderLayerPixels(project, layerId, sw, sh, k) ?: return false
        val fresh = NativeSelect.nWand(px, w, h, (p.x * k).toInt(), (p.y * k).toInt(), tol, if (contiguous) 1 else 0)
        vectorPolygon = null
        vectorOutline = FloatArray(0)
        return commit(fresh, w, h, k)
    }

    fun selectAll(sw: Int, sh: Int, zoom: Float = 1f): Boolean {
        val k = gridK(sw, sh, zoom)
        val w = sw * k
        val h = sh * k
        vectorPolygon = null
        vectorOutline = FloatArray(0)
        return store(ByteArray(w * h) { 1 }, w, h, k)
    }

    fun invert(): Boolean {
        val m = mask ?: return false
        vectorPolygon = null
        vectorOutline = FloatArray(0)
        return store(NativeSelect.nInvert(m, mw * mh), mw, mh, mk)
    }

    /** Expande (units > 0) ou contrai (units < 0) a seleção, em unidades da folha. */
    fun resize(units: Int): Boolean {
        val m = mask ?: return false
        vectorPolygon = null
        vectorOutline = FloatArray(0)
        return store(NativeSelect.nResize(m, mw, mh, units * mk), mw, mh, mk)
    }

    fun smooth(units: Int): Boolean {
        val m = mask ?: return false
        vectorPolygon = null
        vectorOutline = FloatArray(0)
        return store(NativeSelect.nSmooth(m, mw, mh, units * mk), mw, mh, mk)
    }

    fun lift(project: Project, layerId: Long, sw: Int, sh: Int, zoom: Float): LiftResult? {
        val m = mask ?: return null
        val polygon = vectorPolygon
        return if (polygon != null) liftSelection(project, layerId, sw, sh, polygon, zoom)
        else liftMask(project, layerId, sw, sh, m, mw, mh, mk)
    }

    fun eraser(): BrushStroke? {
        val m = mask ?: return null
        return eraserForMask(m, mw, mh, mk)
    }
}
