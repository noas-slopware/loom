plugins {
    alias(libs.plugins.kotlin.jvm)
    alias(libs.plugins.kotlin.serialization)
}

kotlin { jvmToolchain(21) }
java { toolchain { languageVersion.set(JavaLanguageVersion.of(21)) } }
tasks.withType<org.jetbrains.kotlin.gradle.tasks.KotlinCompile>().configureEach {
    compilerOptions { jvmTarget.set(org.jetbrains.kotlin.gradle.dsl.JvmTarget.JVM_17) }
}
tasks.withType<JavaCompile>().configureEach { options.release.set(17) }

dependencies {
    api(libs.okhttp)
    api(libs.serialization.json)
    api(libs.coroutines.core)
    // JNA: the Android app supplies the @aar (with libjnidispatch per ABI), JVM tests the plain jar.
    compileOnly(libs.jna)
    testImplementation(libs.jna)
    testImplementation(libs.junit)
    testImplementation(libs.coroutines.test)
}

val repoRoot = rootProject.projectDir.parentFile
tasks.withType<Test>().configureEach {
    systemProperty("arc.fixtures", File(repoRoot, "tests/arc/fixtures").absolutePath)
    systemProperty("arc.mock", File(repoRoot, "tests/arc/mock/mockarc.py").absolutePath)
    systemProperty("arc.tmp", File(repoRoot, ".tmp-android").absolutePath)
    systemProperty("jna.library.path", "/usr/lib")
    systemProperty("java.io.tmpdir", File(repoRoot, ".tmp-android").absolutePath)
    environment("TMPDIR", File(repoRoot, ".tmp-android").absolutePath)
    maxParallelForks = 4
    maxHeapSize = "1g"
    testLogging { events("passed", "skipped", "failed"); exceptionFormat = org.gradle.api.tasks.testing.logging.TestExceptionFormat.FULL }
}
