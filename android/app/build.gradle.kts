plugins {
    alias(libs.plugins.android.application)
    alias(libs.plugins.kotlin.compose)
    alias(libs.plugins.kotlin.serialization)
    alias(libs.plugins.roborazzi)
}

/** The version comes from the release tag (LOOM_VERSION=1.0.0-beta.6 in CI). The code grows with it: betas are 1 to 98, the release 99. */
val loomVersion: String = providers.environmentVariable("LOOM_VERSION").orNull?.removePrefix("v")?.ifEmpty { null } ?: "1.0.0-dev"
val loomVersionCode: Int = Regex("""(\d+)\.(\d+)\.(\d+)(?:-(?:beta|rc)\.(\d+))?""").matchEntire(loomVersion)?.let { m ->
    val (major, minor, patch, pre) = m.destructured
    require(minor.toInt() < 100 && patch.toInt() < 100 && (pre.ifEmpty { "0" }).toInt() < 99) { "version $loomVersion does not fit a version code" }
    major.toInt() * 1_000_000 + minor.toInt() * 10_000 + patch.toInt() * 100 + (if (pre.isEmpty()) 99 else pre.toInt())
} ?: 1

/** The release key: a PKCS12 file and its password from the environment, never in the repo. Without them, release builds get this machine's debug key. */
val releaseKeystore: String? = providers.environmentVariable("LOOM_ANDROID_KEYSTORE").orNull?.ifEmpty { null }

android {
    namespace = "codes.noa.arc"
    compileSdk { version = release(37) { minorApiLevel = 2 } }

    // libarcalac: Apple's ALAC reference decoder, libarcflac: Xiph's libFLAC (src/main/cpp, docs/arc-protocol.md 15, 15a).
    ndkVersion = "30.0.16248370"
    externalNativeBuild { cmake { path = file("src/main/cpp/CMakeLists.txt"); version = "4.1.2" } }

    defaultConfig {
        ndk { abiFilters += listOf("arm64-v8a", "x86_64") }
        applicationId = "codes.noa.arc"
        minSdk = 28
        targetSdk = 36
        versionCode = loomVersionCode
        versionName = loomVersion
        testInstrumentationRunner = "androidx.test.runner.AndroidJUnitRunner"
    }
    signingConfigs {
        if (releaseKeystore != null) create("release") {
            storeFile = file(releaseKeystore)
            storeType = "PKCS12"
            storePassword = providers.environmentVariable("LOOM_ANDROID_KEYSTORE_PASSWORD").get()
            keyAlias = "loom-arc"
            keyPassword = storePassword
        }
    }
    buildTypes {
        release {
            // R8 (code only: no names are hidden, Loom is open source, and a crash report stays readable).
            isMinifyEnabled = true
            isShrinkResources = true
            proguardFiles(getDefaultProguardFile("proguard-android-optimize.txt"), "proguard-rules.pro")
            signingConfig = signingConfigs.getByName(if (releaseKeystore != null) "release" else "debug")
        }
    }
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
    buildFeatures { compose = true; buildConfig = true }
    testOptions {
        unitTests {
            isIncludeAndroidResources = true
            isReturnDefaultValues = true
        }
    }
    packaging {
        resources.excludes += setOf("META-INF/{AL2.0,LGPL2.1}", "META-INF/LICENSE*", "META-INF/NOTICE*")
    }
}

kotlin { jvmToolchain(21) }

dependencies {
    implementation(project(":proto")) { exclude(group = "net.java.dev.jna") }
    implementation("${libs.jna.get().module}:${libs.versions.jna.get()}@aar")
    implementation(libs.lazysodium.android) { exclude(group = "net.java.dev.jna") }

    implementation(platform(libs.compose.bom))
    implementation(libs.compose.ui)
    implementation(libs.compose.ui.tooling.preview)
    implementation(libs.compose.material3)
    implementation(libs.compose.icons)
    implementation(libs.activity.compose)
    implementation(libs.lifecycle.viewmodel.compose)
    implementation(libs.lifecycle.runtime.compose)
    implementation(libs.browser)
    implementation(libs.datastore)
    implementation(libs.security.crypto)
    implementation(libs.window)
    implementation(libs.media3.exoplayer)
    implementation(libs.media3.hls)
    implementation(libs.media3.session)
    implementation(libs.media3.okhttp)
    implementation(libs.coil.compose)
    implementation(libs.coil.okhttp)
    implementation(libs.coroutines.android)
    implementation(libs.work.runtime)
    // Installs the app's Baseline Profile (src/main/baseline-prof.txt) at install / first start, so the start path is AOT compiled.
    implementation(libs.profileinstaller)

    testImplementation(libs.jna)
    testImplementation(libs.junit)
    testImplementation(libs.robolectric)
    testImplementation(libs.roborazzi)
    testImplementation(libs.roborazzi.compose)
    testImplementation(libs.roborazzi.junit)
    testImplementation(libs.compose.ui.test.junit4)
    testImplementation(libs.androidx.test.core)
    testImplementation(libs.androidx.test.junit)
    testImplementation(libs.coil.test)
    testImplementation(libs.coroutines.test)
    testImplementation(libs.work.testing)
    testImplementation(libs.media3.test.utils)
    testImplementation(libs.media3.test.utils.robolectric)
    debugImplementation(libs.compose.ui.test.manifest)
}

roborazzi {
    outputDir.set(rootProject.layout.projectDirectory.dir("screenshots"))
}

val repoRoot = rootProject.projectDir.parentFile

/** The licence texts of the app and of what is built into it, as assets for Settings > Open source licenses (LicensesScreen). */
abstract class LicenseAssets : DefaultTask() {
    @get:Input abstract val texts: MapProperty<String, String>
    @get:InputFiles val files: Provider<Collection<String>> get() = texts.map { it.values }
    @get:OutputDirectory abstract val out: DirectoryProperty
    @TaskAction fun run() {
        val dir = out.get().asFile.resolve("licenses")
        dir.mkdirs()
        texts.get().forEach { (name, f) -> File(f).copyTo(dir.resolve("$name.txt"), overwrite = true) }
    }
}
val licenseAssets = tasks.register<LicenseAssets>("licenseAssets") {
    val cpp = file("src/main/cpp")
    texts.set(mapOf("loom" to repoRoot.resolve("LICENSE"), "alac" to cpp.resolve("alac/LICENSE"), "flac" to cpp.resolve("flac/COPYING.Xiph"),
        "libusb" to cpp.resolve("libusb/COPYING"), "soxr" to cpp.resolve("soxr/LICENCE"), "lgpl" to cpp.resolve("soxr/COPYING.LGPL"),
        "libsodium" to file("licenses/libsodium.txt"), "mpl" to file("licenses/MPL-2.0.txt")).mapValues { it.value.path })
}
androidComponents { onVariants { v -> v.sources.assets?.addGeneratedSourceDirectory(licenseAssets, LicenseAssets::out) } }

/** The same ALAC JNI sources built for this host, so JVM tests run Apple's decoder for real (AlacHostTest). */
val alacHostLib = layout.buildDirectory.file("alac-host/libarcalac.so")
val buildAlacHost by tasks.registering(Exec::class) {
    val src = file("src/main/cpp")
    val jdk = File(providers.gradleProperty("org.gradle.java.home").orNull ?: System.getProperty("java.home"))
    inputs.dir(src); outputs.file(alacHostLib)
    doFirst { alacHostLib.get().asFile.parentFile.mkdirs() }
    workingDir = src
    // C files as C (gcc) and C++ as C++ (g++), as the NDK's CMake build does, then one shared library.
    val o = alacHostLib.get().asFile.parentFile.absolutePath
    val inc = "-I${jdk}/include -I${jdk}/include/linux -Ialac -O2 -fPIC -Wno-multichar"
    commandLine("sh", "-ec", "for f in alac/ALACBitUtilities.c alac/ag_dec.c alac/dp_dec.c alac/matrix_dec.c alac/EndianPortable.c; do gcc $inc -c \$f -o $o/\$(basename \$f).o; done; " +
        "for f in alac_jni.cpp alac/ALACDecoder.cpp; do g++ $inc -c \$f -o $o/\$(basename \$f).o; done; g++ -shared $o/*.o -o ${alacHostLib.get().asFile.absolutePath}")
}

/** The same FLAC JNI sources (libFLAC 1.5.0) built for this host, so JVM tests run libFLAC for real (FlacTest). */
val flacHostLib = layout.buildDirectory.file("flac-host/libarcflac.so")
val buildFlacHost = tasks.register<Exec>("buildFlacHost") {
    val src = file("src/main/cpp")
    val jdk = File(providers.gradleProperty("org.gradle.java.home").orNull ?: System.getProperty("java.home"))
    inputs.dir(src.resolve("flac")); inputs.file(src.resolve("flac_jni.cpp")); outputs.file(flacHostLib)
    doFirst { flacHostLib.get().asFile.parentFile.mkdirs() }
    workingDir = src
    val o = flacHostLib.get().asFile.parentFile.absolutePath
    val lf = "flac/src/libFLAC"
    val cs = listOf("bitmath", "bitreader", "cpu", "crc", "fixed", "format", "lpc", "md5", "memory", "stream_decoder").joinToString(" ") { "$lf/$it.c" }
    val inc = "-DHAVE_CONFIG_H -DNDEBUG -Iflac -Iflac/include -I$lf/include"
    commandLine("sh", "-ec", "for f in $cs; do gcc -O2 -fPIC -w $inc -c \$f -o $o/\$(basename \$f).o; done; " +
        "g++ -std=c++17 -O2 -fPIC -Wall -Wextra -Wno-unused-parameter $inc -I${jdk}/include -I${jdk}/include/linux -c flac_jni.cpp -o $o/flac_jni.o; " +
        "g++ -shared $o/*.o -lm -o ${flacHostLib.get().asFile.absolutePath}")
}

/** The USB DAC driver (libarcusb with the vendored libusb) built for this host, for its JVM tests (UsbDacTest): parser, packing, JNI. */
val usbHostLib = layout.buildDirectory.file("usb-host/libarcusb.so")
val buildUsbHost = tasks.register<Exec>("buildUsbHost") {
    val src = file("src/main/cpp")
    val jdk = File(providers.gradleProperty("org.gradle.java.home").orNull ?: System.getProperty("java.home"))
    inputs.dir(src.resolve("usbdac")); inputs.dir(src.resolve("libusb")); outputs.file(usbHostLib)
    doFirst { usbHostLib.get().asFile.parentFile.mkdirs() }
    workingDir = src
    val o = usbHostLib.get().asFile.parentFile.absolutePath
    val lu = "libusb/libusb"
    val cs = listOf("core.c", "descriptor.c", "hotplug.c", "io.c", "strerror.c", "sync.c", "os/events_posix.c", "os/threads_posix.c", "os/linux_usbfs.c", "os/linux_netlink.c")
        .joinToString(" ") { "$lu/$it" }
    commandLine("sh", "-ec", "for f in $cs; do gcc -O2 -fPIC -pthread -w -Ilibusb/android -I$lu -I$lu/os -c \$f -o $o/\$(basename \$f).o; done; " +
        "for f in usbdac/uac_desc.cpp usbdac/usbdac.cpp usbdac/usbdac_jni.cpp; do g++ -std=c++17 -O2 -fPIC -pthread -I${jdk}/include -I${jdk}/include/linux -Iusbdac -I$lu -c \$f -o $o/\$(basename \$f).o; done; " +
        "g++ -shared -pthread $o/*.o -o ${usbHostLib.get().asFile.absolutePath}")
}

/** MUSE (libarcmuse with the vendored libsoxr) built for this host, for its JVM tests (MuseTest) and the sink tests. */
val museHostLib = layout.buildDirectory.file("muse-host/libarcmuse.so")
val buildMuseHost = tasks.register<Exec>("buildMuseHost") {
    val src = file("src/main/cpp")
    val jdk = File(providers.gradleProperty("org.gradle.java.home").orNull ?: System.getProperty("java.home"))
    inputs.dir(src.resolve("muse")); inputs.dir(src.resolve("soxr")); outputs.file(museHostLib)
    doFirst { museHostLib.get().asFile.parentFile.mkdirs() }
    workingDir = src
    val o = museHostLib.get().asFile.parentFile.absolutePath
    val cs = listOf("soxr.c", "data-io.c", "dbesi0.c", "filter.c", "fft4g64.c", "cr.c", "cr32.c", "cr64.c", "fft4g32.c").joinToString(" ") { "soxr/$it" }
    commandLine("sh", "-ec", "for f in $cs; do gcc -O2 -fPIC -DSOXR_LIB -w -Isoxr -c \$f -o $o/\$(basename \$f).o; done; " +
        "for f in muse/muse.cpp muse/muse_jni.cpp; do g++ -std=c++17 -O2 -fPIC -I${jdk}/include -I${jdk}/include/linux -Imuse -Isoxr -c \$f -o $o/\$(basename \$f).o; done; " +
        "g++ -shared $o/*.o -lm -o ${museHostLib.get().asFile.absolutePath}")
}

tasks.withType<Test>().configureEach {
    dependsOn(buildAlacHost, buildFlacHost, buildUsbHost, buildMuseHost)
    systemProperty("arc.alac.host", alacHostLib.get().asFile.absolutePath)
    systemProperty("arc.flac.host", flacHostLib.get().asFile.absolutePath)
    systemProperty("arc.usb.host", usbHostLib.get().asFile.absolutePath)
    systemProperty("arc.muse.host", museHostLib.get().asFile.absolutePath)
    // A private repro file (never in the repo): -Parc.alac.private=<path>; the test skips without it.
    systemProperty("arc.alac.private", providers.gradleProperty("arc.alac.private").getOrElse(""))
    systemProperty("arc.fixtures", File(repoRoot, "tests/arc/fixtures").absolutePath)
    systemProperty("arc.mock", File(repoRoot, "tests/arc/mock/mockarc.py").absolutePath)
    systemProperty("arc.tmp", File(repoRoot, ".tmp-android").absolutePath)
    systemProperty("jna.library.path", "/usr/lib")
    systemProperty("java.io.tmpdir", File(repoRoot, ".tmp-android").absolutePath)
    systemProperty("robolectric.pixelCopyRenderMode", "hardware")
    systemProperty("arc.screenshots", rootProject.layout.projectDirectory.dir("screenshots").asFile.absolutePath)
    environment("TMPDIR", File(repoRoot, ".tmp-android").absolutePath)
    maxParallelForks = 6
    maxHeapSize = "2g"
    // A native library binds to one class loader per JVM: the plain-JVM MUSE tests and the Robolectric ones that load
    // libarcmuse each get their own JVM.
    forkEvery = 1
    testLogging { events("passed", "skipped", "failed"); exceptionFormat = org.gradle.api.tasks.testing.logging.TestExceptionFormat.FULL }
}
