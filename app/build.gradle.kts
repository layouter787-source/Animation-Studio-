import java.awt.Color
import java.awt.RenderingHints
import java.awt.image.BufferedImage
import java.io.ByteArrayInputStream
import java.security.KeyStore
import java.util.Base64
import javax.imageio.ImageIO

plugins {
    id("com.android.application")
}

android {
    namespace = "com.animationstudio"
    compileSdk = 35

    defaultConfig {
        applicationId = "com.animationstudio"
        minSdk = 28
        targetSdk = 35
        versionCode = 1
        versionName = "0.1.0"

        externalNativeBuild {
            cmake {
                cppFlags += "-std=c++17"
                // -Pnuvem=sim liga a nuvem (só depois de estar no servidor). -PgoogleCliente=… (o ID do cliente Web do Google) liga a folha das contas; -Ploja=play tira a compra; -Ppolar=producao -PpolarOrg=… -PpolarMensal=… -PpolarVitalicio=… -PpolarPortal=… liga à loja a sério.
                for ((nome, para) in listOf("loja" to "STUDIO_LOJA", "polar" to "STUDIO_POLAR", "polarOrg" to "STUDIO_POLAR_ORG", "polarMensal" to "STUDIO_POLAR_MENSAL", "polarVitalicio" to "STUDIO_POLAR_VITALICIO", "polarPortal" to "STUDIO_POLAR_PORTAL", "googleCliente" to "STUDIO_GOOGLE_CLIENT", "nuvem" to "STUDIO_NUVEM"))
                    (project.findProperty(nome) as String?)?.let { arguments += "-D$para=$it" }
            }
        }
        ndk {
            abiFilters += listOf("arm64-v8a", "armeabi-v7a", "x86_64")
        }
    }

    // Assinatura de release: só se o CI (ou o utilizador) definir KEYSTORE_FILE, KEYSTORE_PASSWORD, KEY_ALIAS e KEY_PASSWORD.
    // Sem essas variáveis o release sai sem assinar (app-release-unsigned.apk).
    // Tolerante a erros comuns: espaços/quebras de linha nos segredos, alias com outras maiúsculas (o JKS guarda-os em
    // minúsculas), alias único na keystore, e palavra-passe da chave igual à da keystore. Escreve no log os aliases que existem.
    val keystorePath: String? = System.getenv("KEYSTORE_FILE")?.trim()?.takeIf { it.isNotEmpty() && File(it).exists() }
    val ksPass: String = System.getenv("KEYSTORE_PASSWORD")?.trim() ?: ""
    var signAlias: String = System.getenv("KEY_ALIAS")?.trim() ?: ""
    var signKeyPass: String = System.getenv("KEY_PASSWORD")?.trim()?.takeIf { it.isNotEmpty() } ?: ksPass
    if (keystorePath != null) {
        val ks = listOf("PKCS12", "JKS").firstNotNullOfOrNull { type ->
            try {
                KeyStore.getInstance(type).also { k -> File(keystorePath).inputStream().use { k.load(it, ksPass.toCharArray()) } }
            } catch (e: Exception) {
                null
            }
        }
        if (ks == null) {
            project.logger.warn("ASSINATURA: não foi possível abrir a keystore (formato inválido ou KEYSTORE_PASSWORD errada).")
        } else {
            val aliases = ks.aliases().toList()
            project.logger.lifecycle("ASSINATURA: aliases na keystore = $aliases; KEY_ALIAS pedido tem ${signAlias.length} caracteres")
            val match = aliases.firstOrNull { it == signAlias } ?: aliases.firstOrNull { it.equals(signAlias, ignoreCase = true) }
            if (match != null) {
                signAlias = match
            } else if (aliases.size == 1) {
                project.logger.warn("ASSINATURA: KEY_ALIAS não existe; a usar o único alias da keystore (${aliases[0]}).")
                signAlias = aliases[0]
            } else {
                project.logger.warn("ASSINATURA: KEY_ALIAS não existe e há vários aliases: $aliases")
            }
            val keyOk = try { ks.getKey(signAlias, signKeyPass.toCharArray()) != null } catch (e: Exception) { false }
            if (!keyOk && signKeyPass != ksPass) {
                val ok2 = try { ks.getKey(signAlias, ksPass.toCharArray()) != null } catch (e: Exception) { false }
                if (ok2) {
                    project.logger.warn("ASSINATURA: KEY_PASSWORD não abre a chave; a usar a KEYSTORE_PASSWORD.")
                    signKeyPass = ksPass
                } else {
                    project.logger.warn("ASSINATURA: nem KEY_PASSWORD nem KEYSTORE_PASSWORD abrem a chave '$signAlias'.")
                }
            } else if (!keyOk) {
                project.logger.warn("ASSINATURA: a palavra-passe não abre a chave '$signAlias'.")
            }
        }
    }
    signingConfigs {
        if (keystorePath != null) {
            create("release") {
                storeFile = File(keystorePath)
                storePassword = ksPass
                keyAlias = signAlias
                keyPassword = signKeyPass
            }
        }
    }
    buildTypes {
        release {
            isMinifyEnabled = false
            if (keystorePath != null) signingConfig = signingConfigs.getByName("release")
        }
    }
    // O lint de release não deve impedir a geração dos pacotes.
    lint {
        checkReleaseBuilds = false
        abortOnError = false
    }

    externalNativeBuild {
        cmake {
            path = file("src/main/cpp/CMakeLists.txt")
            version = "3.22.1"
        }
    }

    // O primeiro plano do ícone do app é gerado em build/generated/icon-res a partir de icon/app_icon_*.b64.
    sourceSets {
        getByName("main") {
            res.srcDir(layout.buildDirectory.dir("generated/icon-res"))
            // A única peça em Java: a folha das contas do Google (src/main/folha). O Kotlin antigo em src/main/java não entra.
            java.setSrcDirs(listOf("src/main/folha"))
        }
    }
}

dependencies {
    // Só para a folha das contas do Google (Folha.java).
    implementation("androidx.credentials:credentials:1.5.0")
    implementation("androidx.credentials:credentials-play-services-auth:1.5.0")
    implementation("com.google.android.libraries.identity.googleid:googleid:1.1.1")
}

// Ícone: junta as partes em base64 (icon/app_icon_01.b64, 02, …) e descodifica o JPEG; escreve o PNG do primeiro
// plano do ícone adaptativo, com a imagem a 78% da tela para não ser cortada pela máscara do launcher.
// Se faltar ou estiver danificado, gera-se um quadrado liso para o build nunca falhar por isso.
val generateLauncherIcon by tasks.registering {
    val parts = fileTree("icon") { include("app_icon_*.b64") }
    val outDir = layout.buildDirectory.dir("generated/icon-res")
    inputs.files(parts)
    outputs.dir(outDir)
    doLast {
        System.setProperty("java.awt.headless", "true")
        val size = 432
        val out = BufferedImage(size, size, BufferedImage.TYPE_INT_ARGB)
        try {
            val text = parts.files.sortedBy { it.name }.joinToString("") { it.readText().trim() }
            val bytes = Base64.getMimeDecoder().decode(text)
            val img = ImageIO.read(ByteArrayInputStream(bytes)) ?: throw IllegalStateException("imagem inválida")
            val target = (size * 0.78).toInt()
            val g = out.createGraphics()
            g.setRenderingHint(RenderingHints.KEY_INTERPOLATION, RenderingHints.VALUE_INTERPOLATION_BICUBIC)
            g.setRenderingHint(RenderingHints.KEY_RENDERING, RenderingHints.VALUE_RENDER_QUALITY)
            g.drawImage(img, (size - target) / 2, (size - target) / 2, target, target, null)
            g.dispose()
        } catch (e: Exception) {
            logger.warn("Ícone: não foi possível ler icon/app_icon_*.b64 (${e.message}); a usar um ícone simples")
            val g = out.createGraphics()
            g.color = Color(0x12, 0x20, 0x41)
            g.fillRect(size / 8, size / 8, size * 3 / 4, size * 3 / 4)
            g.dispose()
        }
        val dir = outDir.get().asFile.resolve("mipmap-xxxhdpi")
        dir.mkdirs()
        ImageIO.write(out, "png", dir.resolve("ic_launcher_foreground.png"))
    }
}

// Testes C++ do motor: compila e corre cada um no computador do CI. Falha o build se algum falhar.
val testNativeCpp by tasks.registering {
    val cpp = file("src/main/cpp")
    val outDir = layout.buildDirectory.dir("host-tests")
    inputs.files(fileTree(cpp) { include("studio_*.hpp", "tests/*.cpp", "tests/png_cases.hpp", "tests/pro_on.hpp", "tests/seal_cases.hpp") })
    outputs.dir(outDir)
    doLast {
        outDir.get().asFile.mkdirs()
        val names = listOf("studio_cloud_test", "studio_solid_test", "studio_forge_test", "studio_heavy_test", "studio_passage_test", "studio_beat_test", "studio_retouch_test", "studio_vocal_test", "studio_console_test", "studio_maker_test", "studio_key3d_test", "studio_workshop_test", "studio_sculpt_test", "studio_carve_test", "studio_sector_test", "studio_grade_test", "studio_editor_test", "studio_lock_test", "studio_pro_test", "studio_seal_test", "studio_till_test", "studio_world_test", "studio_scenery_test", "studio_seat_test", "studio_rig_test", "studio_puppet_test", "studio_net_test", "studio_skin_test", "studio_mesh_test", "studio_camera_test", "studio_motion_test", "studio_bones_test", "studio_voice_test", "studio_mouth_test", "studio_tween_test", "studio_take_test", "studio_stills_test", "studio_moves_test", "studio_film_test", "studio_clip_test", "studio_style_test", "studio_wand_test", "studio_dropper_test", "studio_learn_test", "studio_lang_test", "studio_suite_test", "studio_canvas_test", "studio_view_test", "studio_raster_test", "studio_stroke_test", "studio_tune_test", "studio_field_test", "studio_render_test", "studio_brushspec_test", "studio_library_test", "studio_brushlist_test", "studio_colors_test", "studio_png_test", "studio_image_test", "studio_pfile_test", "studio_pdoc_test", "studio_pimport_test", "studio_pstore_test", "studio_space_test", "studio_effects_test", "studio_passages_test", "studio_trims_test", "studio_lettering_test", "studio_rescue_test", "studio_desk_test", "studio_dcomp_test", "studio_dpaint_test", "studio_gesture_test", "studio_snap_test", "studio_dedit_test", "studio_dthumb_test", "studio_dfill_test", "studio_cut_test", "studio_intake_test", "studio_photo_test", "studio_zip_test", "studio_export_test", "studio_reference_test", "studio_sound_test", "studio_tracks_test", "studio_timing_test", "studio_frames_test", "studio_dlasso_test", "studio_pick_test", "studio_blocks_test", "studio_thumbs_test", "studio_derase_test", "studio_dpatch_test", "studio_dlive_test", "studio_dthreads_test", "studio_dfillhair_test", "studio_bucket_test", "studio_app_test", "studio_icon_test", "studio_overlay_test", "studio_monkey_test", "studio_paint_test", "studio_layers_test", "studio_photo_ui_test", "studio_ui_test")
        // Três de cada vez: só com classes que o Kotlin do Gradle vê sem "java." (aqui "java" é a extensão do Gradle).
        val queue = ArrayDeque(names)
        val lock = Any()
        val failures = mutableListOf<String>()
        fun one(name: String): String? {
            val exe = outDir.get().file(name).asFile
            val build = ProcessBuilder("g++", "-std=c++17", "-O1", "-Wall", "-Wextra", "-pthread", "-I..", "-I.", "tests/$name.cpp", "-o", exe.absolutePath)
                .directory(cpp).redirectErrorStream(true).start()
            val buildLog = build.inputStream.bufferedReader().readText()
            if (build.waitFor() != 0) return "Falhou a compilar $name:\n$buildLog"
            val run = ProcessBuilder(exe.absolutePath).directory(cpp).redirectErrorStream(true).start()  // o teste das línguas lê o código
            val runLog = run.inputStream.bufferedReader().readText()
            if (run.waitFor() != 0) return "Teste C++ $name falhou:\n$runLog"
            logger.lifecycle("C++ $name: ${runLog.trim().lines().lastOrNull() ?: "ok"}")
            return null
        }
        val workers = (1..maxOf(1, minOf(3, Runtime.getRuntime().availableProcessors()))).map {
            Thread {
                while (true) {
                    val name = synchronized(lock) { queue.removeFirstOrNull() } ?: break
                    val bad = try { one(name) } catch (e: Exception) { "Teste C++ $name: ${e.message}" }
                    if (bad != null) synchronized(lock) { failures.add(name) }
                }
            }.also { it.start() }
        }
        for (w in workers) w.join()
        // Muitos testes medem o tempo (nenhuma imagem pode demorar demais) e, com outros a correr ao lado, a máquina é mais lenta.
        // O que falhou volta a correr sozinho, como corria antes: só conta como falha se falhar assim.
        val again = failures.toList()
        failures.clear()
        for (name in again) {
            val bad = try { one(name) } catch (e: Exception) { "Teste C++ $name: ${e.message}" }
            if (bad != null) failures.add(bad) else logger.lifecycle("C++ $name: passou sozinho (com outros ao lado tinha falhado)")
        }
        if (failures.isNotEmpty()) throw GradleException(failures.joinToString("\n\n"))
    }
}

tasks.withType<Test>().configureEach {
    dependsOn(testNativeCpp)
}

tasks.named("preBuild") {
    dependsOn(generateLauncherIcon)
}
