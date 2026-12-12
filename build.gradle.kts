plugins {
    id("com.android.application") version "8.7.3" apply false
    id("org.jetbrains.kotlin.android") version "2.0.21" apply false
    id("org.jetbrains.kotlin.plugin.compose") version "2.0.21" apply false
}

// Diagnóstico: erros de compilação (linhas "e: ") e testes falhados passam a anotações do GitHub Actions,
// visíveis sem abrir o registo completo.
subprojects {
    tasks.configureEach {
        if (name.startsWith("compile")) {
            logging.addStandardErrorListener(
                org.gradle.api.logging.StandardOutputListener { m ->
                    m.toString().lineSequence().filter { it.startsWith("e: ") }.take(30)
                        .forEach { println("::error::" + it.replace("%", "%25").take(500)) }
                },
            )
        }
    }
    tasks.withType<Test>().configureEach {
        addTestListener(object : org.gradle.api.tasks.testing.TestListener {
            override fun beforeSuite(suite: org.gradle.api.tasks.testing.TestDescriptor) {}
            override fun afterSuite(suite: org.gradle.api.tasks.testing.TestDescriptor, result: org.gradle.api.tasks.testing.TestResult) {}
            override fun beforeTest(test: org.gradle.api.tasks.testing.TestDescriptor) {}
            override fun afterTest(test: org.gradle.api.tasks.testing.TestDescriptor, result: org.gradle.api.tasks.testing.TestResult) {
                if (result.resultType == org.gradle.api.tasks.testing.TestResult.ResultType.FAILURE) {
                    println("::error::TESTE FALHOU ${test.className}.${test.name}: " + (result.exception?.message ?: "").replace("%", "%25").replace("\n", " ").take(400))
                }
            }
        })
    }
}
