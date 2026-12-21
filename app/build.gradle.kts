import java.awt.Color
import java.awt.RenderingHints
import java.awt.image.BufferedImage
import java.io.ByteArrayInputStream
import java.security.KeyStore
import java.util.Base64
import javax.imageio.ImageIO

plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
    id("org.jetbrains.kotlin.plugin.compose")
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
            // Texturas da AnimBrush (stamps.abpack), copiadas de third_party/AnimBrush/assets se existirem.
            assets.srcDir(layout.buildDirectory.dir("generated/animbrush-assets"))
        }
    }

    buildFeatures {
        compose = true
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
    kotlinOptions {
        jvmTarget = "17"
        // PointerInputChange.historical (traço suave) e combinedClickable são APIs experimentais.
        freeCompilerArgs += listOf(
            "-opt-in=androidx.compose.ui.ExperimentalComposeUiApi",
            "-opt-in=androidx.compose.foundation.ExperimentalFoundationApi",
            "-opt-in=androidx.compose.material3.ExperimentalMaterial3Api",
        )
    }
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

// AnimBrush.zip na raiz do repositório: extrai para third_party/AnimBrush (sem a pasta de topo, se existir) quando
// a pasta ainda não está lá. Corre antes da configuração do CMake e do copyAnimBrushPack.
val extractAnimBrush by tasks.registering(Copy::class) {
    val zip = rootProject.layout.projectDirectory.file("AnimBrush.zip").asFile
    val target = rootProject.layout.projectDirectory.dir("third_party/AnimBrush").asFile
    onlyIf { zip.exists() && !File(target, "include").exists() }
    from({ zipTree(zip) })
    into(target)
    includeEmptyDirs = false
    eachFile {
        val parts = relativePath.segments
        if (parts.size > 1 && parts[0] == "AnimBrush") {
            relativePath = RelativePath(true, *parts.drop(1).toTypedArray())
        }
    }
    exclude("**/__MACOSX/**", "**/.DS_Store")
}

tasks.configureEach {
    if (name.startsWith("configureCMake") || name.startsWith("buildCMake") || name.startsWith("generateJsonModel")) {
        dependsOn(extractAnimBrush)
    }
}

// AnimBrush: só o pack de texturas vai para os assets (os PNG originais ficam de fora). Sem a pasta, não faz nada.
val copyAnimBrushPack by tasks.registering(Copy::class) {
    val pack = rootProject.layout.projectDirectory.file("third_party/AnimBrush/assets/stamps.abpack").asFile
    from(pack)
    into(layout.buildDirectory.dir("generated/animbrush-assets"))
    dependsOn(extractAnimBrush)
    onlyIf { pack.exists() }
}

// Testes JVM do núcleo C++: compila o núcleo (modelo do projeto + ponte JNI) para o computador que corre os testes e
// diz à JVM onde o encontrar. Precisa de g++ e dos cabeçalhos JNI do JDK (existem nos executores do CI).
val buildHostStudio by tasks.registering(Exec::class) {
    val src = file("src/main/cpp")
    val out = layout.buildDirectory.file("host/libstudio_host.so")
    val javaHome = System.getProperty("java.home")
    inputs.files(fileTree(src) { include("studio_*.hpp", "studio_jni.cpp", "studio_guides_jni.cpp") })
    outputs.file(out)
    doFirst { out.get().asFile.parentFile.mkdirs() }
    commandLine(
        "g++", "-std=c++17", "-O1", "-shared", "-fPIC", "-pthread",
        "-I$javaHome/include", "-I$javaHome/include/linux", "-I${src.absolutePath}",
        "${src.absolutePath}/studio_jni.cpp", "${src.absolutePath}/studio_guides_jni.cpp", "-o", out.get().asFile.absolutePath,
    )
}

tasks.withType<Test>().configureEach {
    dependsOn(buildHostStudio)
    // Se o processo dos testes morrer (erro de memória no C++), o log mostra o último teste que arrancou.
    testLogging {
        events("started", "failed")
        showStandardStreams = true
    }
    systemProperty("studio.native.path", layout.buildDirectory.file("host/libstudio_host.so").get().asFile.absolutePath)
}

// Testes C++ do motor de rigging (ossos, pesos, malha): compila e corre cada um no computador do CI. Falha o build se algum falhar.
val testNativeCpp by tasks.registering {
    val cpp = file("src/main/cpp")
    val outDir = layout.buildDirectory.dir("host-tests")
    inputs.files(fileTree(cpp) { include("studio_*.hpp", "tests/studio_rig_test.cpp", "tests/studio_skin_test.cpp", "tests/studio_mesh_test.cpp", "tests/studio_camera_test.cpp", "tests/studio_canvas_test.cpp", "tests/studio_view_test.cpp", "tests/studio_raster_test.cpp", "tests/studio_stroke_test.cpp", "tests/studio_render_test.cpp", "tests/studio_brushspec_test.cpp", "tests/studio_png_test.cpp", "tests/studio_image_test.cpp", "tests/png_cases.hpp", "tests/studio_pfile_test.cpp", "tests/studio_pdoc_test.cpp", "tests/studio_pimport_test.cpp", "tests/studio_pstore_test.cpp", "tests/studio_dcomp_test.cpp", "tests/studio_dpaint_test.cpp", "tests/studio_gesture_test.cpp", "tests/studio_dedit_test.cpp", "tests/studio_dthumb_test.cpp", "tests/studio_dfill_test.cpp", "tests/studio_dlasso_test.cpp", "tests/studio_derase_test.cpp", "tests/studio_dpatch_test.cpp", "tests/studio_dlive_test.cpp", "tests/studio_dthreads_test.cpp", "tests/studio_dfillhair_test.cpp") })
    outputs.dir(outDir)
    doLast {
        outDir.get().asFile.mkdirs()
        for (name in listOf("studio_rig_test", "studio_skin_test", "studio_mesh_test", "studio_camera_test", "studio_canvas_test", "studio_view_test", "studio_raster_test", "studio_stroke_test", "studio_render_test", "studio_brushspec_test", "studio_png_test", "studio_image_test", "studio_pfile_test", "studio_pdoc_test", "studio_pimport_test", "studio_pstore_test", "studio_dcomp_test", "studio_dpaint_test", "studio_gesture_test", "studio_dedit_test", "studio_dthumb_test", "studio_dfill_test", "studio_dlasso_test", "studio_derase_test", "studio_dpatch_test", "studio_dlive_test", "studio_dthreads_test", "studio_dfillhair_test")) {
            val exe = outDir.get().file(name).asFile
            val build = ProcessBuilder("g++", "-std=c++17", "-O1", "-Wall", "-Wextra", "-pthread", "-I..", "-I.", "tests/$name.cpp", "-o", exe.absolutePath)
                .directory(cpp).redirectErrorStream(true).start()
            val buildLog = build.inputStream.bufferedReader().readText()
            if (build.waitFor() != 0) throw GradleException("Falhou a compilar $name:\n$buildLog")
            val run = ProcessBuilder(exe.absolutePath).redirectErrorStream(true).start()
            val runLog = run.inputStream.bufferedReader().readText()
            if (run.waitFor() != 0) throw GradleException("Teste C++ $name falhou:\n$runLog")
            logger.lifecycle("C++ $name: ${runLog.trim().lines().lastOrNull() ?: "ok"}")
        }
    }
}

tasks.withType<Test>().configureEach {
    dependsOn(testNativeCpp)
}

tasks.named("preBuild") {
    dependsOn(generateLauncherIcon)
    dependsOn(copyAnimBrushPack)
}

dependencies {
    implementation(platform("androidx.compose:compose-bom:2025.05.00"))
    implementation("androidx.activity:activity-compose:1.10.0")
    implementation("androidx.compose.ui:ui")
    implementation("androidx.compose.ui:ui-graphics")
    implementation("androidx.compose.ui:ui-tooling-preview")
    implementation("androidx.compose.material3:material3")
    implementation("androidx.compose.material:material-icons-extended")
    implementation("androidx.lifecycle:lifecycle-runtime-ktx:2.8.7")
    debugImplementation("androidx.compose.ui:ui-tooling")

    testImplementation("junit:junit:4.13.2")
    // org.json real para testar a (des)serialização na JVM (o android.jar só tem stubs).
    testImplementation("org.json:json:20240303")
}
