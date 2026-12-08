package com.animationstudio.domain

import kotlin.math.hypot

/**
 * Geometria da transformação em perspetiva do laço (como a "Forma de Perspetiva" do Ibis Paint X).
 * O quadrilátero tem 4 cantos na ordem: 0 = topo-esquerda, 1 = topo-direita, 2 = baixo-direita, 3 = baixo-esquerda.
 *  - arrastar um canto deforma livremente (efeito de perspetiva);
 *  - arrastar o meio de uma aresta estica ou comprime o desenho ao longo da normal dessa aresta;
 *  - o pivô (por defeito, a interseção das diagonais em X) é o centro da rotação.
 */
object QuadTransform {
    const val NONE = 0
    const val BODY = 1
    const val CORNER0 = 10
    const val EDGE0 = 20
    const val PIVOT = 30
    const val ROTATE = 31

    private fun xy(q: List<Point>): FloatArray = q.toXy()

    /** Interseção das diagonais (X); se forem paralelas, a média dos cantos. */
    fun centroid(q: List<Point>): Point = NativeEdit.nQuadPoint(xy(q), 0, 0).let { Point(it[0], it[1]) }

    fun edgeMid(q: List<Point>, i: Int): Point = NativeEdit.nQuadPoint(xy(q), 1, i).let { Point(it[0], it[1]) }

    /** Normal unitária da aresta [i], a apontar para fora do quadrilátero. */
    fun outwardNormal(q: List<Point>, i: Int): Point = NativeEdit.nQuadPoint(xy(q), 2, i).let { Point(it[0], it[1]) }

    /** Pega de rotação: [dist] acima do meio da aresta de cima. */
    fun rotateHandle(q: List<Point>, dist: Float): Point {
        val m = edgeMid(q, 0)
        val n = outwardNormal(q, 0)
        return Point(m.x + n.x * dist, m.y + n.y * dist)
    }

    /** Move a aresta [i] só ao longo da sua normal: estica ou comprime sem incliná-la. */
    fun dragEdge(q: List<Point>, i: Int, dx: Float, dy: Float): List<Point> = NativeEdit.nQuadDragEdge(xy(q), i, dx, dy).toPoints()

    fun translate(q: List<Point>, dx: Float, dy: Float): List<Point> = q.map { Point(it.x + dx, it.y + dy) }

    fun rotate(q: List<Point>, pivot: Point, rad: Float): List<Point> = NativeEdit.nQuadRotate(xy(q), pivot.x, pivot.y, rad).toPoints()

    /** Área sem sinal pela fórmula do cordão (para rejeitar quadriláteros colapsados). */
    fun area(q: List<Point>): Float = NativeEdit.nQuadArea(xy(q))

    /** O que está sob o toque (sx, sy) em coordenadas de ecrã: pega, canto, aresta, pivô ou corpo. */
    fun hit(q: List<Point>, pivot: Point, v: ViewTransform, sx: Float, sy: Float, slop: Float): Int {
        fun near(p: Point, r: Float): Boolean {
            val s = v.projectToScreen(p)
            return hypot(sx - s.x, sy - s.y) <= r
        }
        if (near(rotateHandle(q, slop / v.scale), slop)) return ROTATE
        if (near(pivot, slop * 0.7f)) return PIVOT
        for (i in 0 until 4) if (near(q[i], slop)) return CORNER0 + i
        for (i in 0 until 4) if (near(edgeMid(q, i), slop)) return EDGE0 + i
        return if (Lasso.pointInPolygon(Point(sx, sy), q.map { v.projectToScreen(it) })) BODY else NONE
    }
}
