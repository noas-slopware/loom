package codes.noa.arc.player

import android.content.Context
import androidx.annotation.OptIn
import androidx.media3.common.util.UnstableApi
import androidx.media3.exoplayer.audio.AudioOutput
import androidx.media3.exoplayer.audio.AudioOutputProvider
import androidx.media3.exoplayer.audio.AudioTrackAudioOutputProvider
import androidx.media3.exoplayer.audio.DefaultAudioOffloadSupportProvider
import androidx.media3.exoplayer.audio.ForwardingAudioOutput
import androidx.media3.exoplayer.audio.ForwardingAudioOutputProvider
import java.io.File
import java.io.FileOutputStream
import java.nio.ByteBuffer

/**
 * Debug builds only: records every byte the app hands to Android's AudioTrack, as Media3's own default output would
 * get it, into `files/capture/` (one `.raw` per output plus a `.log` of writes, flushes and pauses). On when
 * `files/capture/on` exists. Lets the lab emulator prove what a phone would play.
 */
@OptIn(UnstableApi::class)
object OutputCapture {
    fun dir(ctx: Context) = File(ctx.filesDir, "capture")
    fun enabled(ctx: Context) = codes.noa.arc.BuildConfig.DEBUG && File(dir(ctx), "on").exists()

    fun provider(ctx: Context): AudioOutputProvider {
        val base = AudioTrackAudioOutputProvider.Builder(ctx).setAudioOffloadSupportProvider(DefaultAudioOffloadSupportProvider(ctx)).build()
        val dir = dir(ctx)
        return object : ForwardingAudioOutputProvider(base) {
            override fun getAudioOutput(config: AudioOutputProvider.OutputConfig): AudioOutput {
                val out = super.getAudioOutput(config)
                val name = "${System.currentTimeMillis()}-${config.sampleRate}-e${config.encoding}-m${config.channelMask}"
                val raw = FileOutputStream(File(dir, "$name.raw"))
                val log = File(dir, "$name.log").bufferedWriter()
                var total = 0L
                return object : ForwardingAudioOutput(out) {
                    override fun write(buffer: ByteBuffer, encodedAccessUnitCount: Int, presentationTimeUs: Long): Boolean {
                        val start = buffer.position()
                        val done = super.write(buffer, encodedAccessUnitCount, presentationTimeUs)
                        val n = buffer.position() - start
                        if (n > 0) {
                            val tmp = ByteArray(n); buffer.duplicate().apply { position(start); limit(start + n) }.get(tmp); raw.write(tmp)
                        }
                        log.write("w pts=$presentationTimeUs n=$n left=${buffer.remaining()} done=$done at=$total\n")
                        total += n
                        return done
                    }
                    override fun flush() { log.write("flush at=$total\n"); super.flush() }
                    override fun pause() { log.write("pause at=$total\n"); super.pause() }
                    override fun play() { log.write("play at=$total\n"); super.play() }
                    override fun release() { log.write("release at=$total\n"); log.close(); raw.close(); super.release() }
                }
            }
        }
    }
}
