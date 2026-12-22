package codes.noa.arc.proto

import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.jsonObject
import kotlinx.serialization.json.jsonPrimitive
import java.io.File
import java.nio.file.Files
import java.util.concurrent.TimeUnit

/** Starts tests/arc/mock/mockarc.py on a free port with its own state dir; parses its first stdout line. [ui] adds `--ui` (uidata.py). */
class MockArc(val ui: Boolean = false) : AutoCloseable {
    val proc: Process
    val info: JsonObject
    val stateDir: File = Files.createTempDirectory(File(System.getProperty("arc.tmp")).apply { mkdirs() }.toPath(), "mock-").toFile()

    init {
        val cmd = listOf("python3", "-I", System.getProperty("arc.mock"), "--port", "0", "--state", stateDir.absolutePath) + (if (ui) listOf("--ui") else emptyList())
        proc = ProcessBuilder(cmd)
            .redirectError(File(stateDir, "stderr.log")).start()
        val line = proc.inputStream.bufferedReader().readLine() ?: error("mock printed nothing: " + File(stateDir, "stderr.log").readText())
        info = ArcJson.parseToJsonElement(line).jsonObject
    }

    private fun s(k: String) = info[k]!!.jsonPrimitive.content
    val port get() = s("port").toInt()
    val coreId get() = s("coreId")
    val profileId get() = s("profileId")
    val pin get() = s("coreCertSha256")
    val constants: AppConstants get() = AppConstants.parse(File(s("constants")).readText())
    /** The stand-in of Roon's public ARC APK (doc 14), served with Range and ETag. */
    val apkUrl get() = s("apkUrl")
    fun track(k: String) = info["tracks"]!!.jsonObject[k]!!.jsonPrimitive.content
    val bases: CloudBases get() {
        val b = info["bases"]!!.jsonObject
        fun g(k: String) = b[k]!!.jsonPrimitive.content
        return CloudBases(account = g("account"), accounts = g("accounts"), auth = g("auth"), roonservice = g("roonservice"),
            download = b["download"]?.jsonPrimitive?.content ?: CloudBases().download, opra = b["opra"]?.jsonPrimitive?.content ?: CloudBases().opra)
    }
    /** Cloud and Core share the mock's self-signed cert; nothing but 127.0.0.1 may resolve. */
    fun netConfig() = NetConfig(bases = bases, corePin = pin, cloudPin = pin, allowHosts = setOf("127.0.0.1"))
    fun requestLog(): String = File(stateDir, "requests.log").takeIf { it.exists() }?.readText() ?: ""

    override fun close() {
        proc.destroy(); if (!proc.waitFor(3, TimeUnit.SECONDS)) proc.destroyForcibly()
        stateDir.deleteRecursively()
    }
}
