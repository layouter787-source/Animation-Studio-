package com.animationstudio.domain

import com.animationstudio.domain.BrushLibrary.ELEMENTS
import com.animationstudio.domain.BrushLibrary.GRASSES
import com.animationstudio.domain.BrushLibrary.LIGHT
import com.animationstudio.domain.BrushLibrary.SMOKEFIRE
import com.animationstudio.domain.BrushLibrary.TREES
import com.animationstudio.domain.BrushLibrary.VEGETATION

/**
 * Pincéis de carimbo procedural: as formas nascem no C++ (studio_stamps.hpp, sem imagens) e pintam sempre com a cor
 * escolhida, por isso trocar de cor muda o pincel todo (sem cores próprias presas). Só definições: o desenho é do motor.
 */
object ProcBrushes {
    private const val FREE = 6.2832f

    private fun p(
        id: String, name: String, cat: String, kind: Int, size: Float, spacing: Float, sizeJitter: Float = 0.2f,
        scatter: Float = 0f, rot: Float = 0f, follow: Boolean = false, keywords: String = "",
    ) = BrushPreset(
        "p_$id", name, cat, BrushKind.BRUSH, size, 1f, 0f, 1f, spacing = spacing, scatter = scatter, sizeJitter = sizeJitter,
        keywords = keywords, proc = kind, rotJitter = rot, follow = follow,
    )

    val presets: List<BrushPreset> = listOf(
        // Luz
        p("glow_soft", "Luz suave", LIGHT, NativeStamps.GLOW_SOFT, 60f, 0.18f, 0.05f, keywords = "brilho halo"),
        p("glow_small", "Brilho pequeno", LIGHT, NativeStamps.GLOW_SMALL, 24f, 0.2f, 0.1f, keywords = "ponto luz"),
        p("glow_big", "Brilho grande", LIGHT, NativeStamps.GLOW_BIG, 110f, 0.2f, 0.05f, keywords = "halo névoa luz"),
        // Fumo
        p("smoke", "Fumo suave", SMOKEFIRE, NativeStamps.SMOKE, 90f, 0.3f, 0.3f, 0.2f, FREE, keywords = "nuvem fumaça"),
        // Árvores
        p("foliage", "Folhagem", TREES, NativeStamps.FOLIAGE, 70f, 0.4f, 0.3f, 0.15f, FREE, keywords = "copa árvore folhas"),
        p("canopy_rough", "Copa áspera", TREES, NativeStamps.BLOB_ROUGH, 80f, 0.35f, 0.3f, 0.1f, FREE, keywords = "copa árvore arbusto"),
        p("pine", "Pinheiro", TREES, NativeStamps.FROND, 60f, 0.5f, 0.25f, 0.1f, 0.5f, true, keywords = "ramo pinheiro conífera"),
        // Relva e plantas
        p("grass_thin", "Erva fina", GRASSES, NativeStamps.GRASS_THIN, 50f, 0.5f, 0.3f, 0.3f, 0.6f, keywords = "capim relva"),
        p("tuft", "Tufo de erva", GRASSES, NativeStamps.TUFT, 40f, 0.55f, 0.3f, 0.2f, 0.5f, keywords = "relva capim"),
        p("tuft_big", "Tufo grande", GRASSES, NativeStamps.TUFT_BIG, 70f, 0.6f, 0.3f, 0.2f, 0.4f, keywords = "relva capim mato"),
        p("fan", "Folhas em leque", VEGETATION, NativeStamps.FAN, 60f, 0.7f, 0.3f, 0.2f, 0.5f, keywords = "palmeira planta folhas"),
        p("fern", "Feto", VEGETATION, NativeStamps.FROND, 70f, 0.8f, 0.3f, 0.3f, 1.2f, keywords = "planta folhas"),
        // Elementos
        p("disc", "Círculo", ELEMENTS, NativeStamps.DISC, 20f, 0.3f, 0f, keywords = "ponto bola"),
        p("paw", "Pegadas de pata", ELEMENTS, NativeStamps.PAW, 36f, 1.6f, 0.1f, 0.0f, 0.3f, true, keywords = "animal rasto"),
    )
}
