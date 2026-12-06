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

    fun clear() {
        mask = null
        outline = FloatArray(0)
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
        val fresh = when (mode) {
            SelMode.LASSO -> {
                if (pts.size < 3) return false
                val xy = FloatArray(pts.size * 2)
                for (i in pts.indices) { xy[2 * i] = pts[i].x; xy[2 * i + 1] = pts[i].y }
                NativeSelect.nPolygon(w, h, k, xy, pts.size)
            }
            SelMode.RECT, SelMode.ELLIPSE -> {
                if (pts.size < 2) return false
                val a = pts.first()
                val b = pts.last()
                NativeSelect.nShape(w, h, k, a.x, a.y, b.x, b.y, if (mode == SelMode.ELLIPSE) 1 else 0)
            }
            SelMode.WAND -> return false
        }
        return commit(fresh, w, h, k)
    }

    /** Varinha mágica: seleciona a cor tocada, tal como está desenhada na camada [layerId] do frame atual. */
    fun applyWand(project: Project, layerId: Long, sw: Int, sh: Int, p: Point, zoom: Float = 1f): Boolean {
        val k = gridK(sw, sh, zoom)
        val w = sw * k
        val h = sh * k
        val px = renderLayerPixels(project, layerId, sw, sh, k) ?: return false
        val fresh = NativeSelect.nWand(px, w, h, (p.x * k).toInt(), (p.y * k).toInt(), tol, if (contiguous) 1 else 0)
        return commit(fresh, w, h, k)
    }

    fun selectAll(sw: Int, sh: Int, zoom: Float = 1f): Boolean {
        val k = gridK(sw, sh, zoom)
        val w = sw * k
        val h = sh * k
        return store(ByteArray(w * h) { 1 }, w, h, k)
    }

    fun invert(): Boolean {
        val m = mask ?: return false
        return store(NativeSelect.nInvert(m, mw * mh), mw, mh, mk)
    }

    /** Expande (units > 0) ou contrai (units < 0) a seleção, em unidades da folha. */
    fun resize(units: Int): Boolean {
        val m = mask ?: return false
        return store(NativeSelect.nResize(m, mw, mh, units * mk), mw, mh, mk)
    }

    fun smooth(units: Int): Boolean {
        val m = mask ?: return false
        return store(NativeSelect.nSmooth(m, mw, mh, units * mk), mw, mh, mk)
    }

    fun lift(project: Project, layerId: Long, sw: Int, sh: Int): LiftResult? {
        val m = mask ?: return null
        return liftMask(project, layerId, sw, sh, m, mw, mh, mk)
    }

    fun eraser(): BrushStroke? {
        val m = mask ?: return null
        return eraserForMask(m, mw, mh, mk)
    }
}
