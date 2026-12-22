package codes.noa.arc

import androidx.media3.common.C
import androidx.media3.common.Format
import androidx.media3.common.MimeTypes
import androidx.media3.common.util.Util
import androidx.media3.exoplayer.audio.AudioSink
import codes.noa.arc.player.usb.ActiveDac
import codes.noa.arc.player.usb.DacAlt
import codes.noa.arc.player.usb.DacInfo
import codes.noa.arc.player.usb.DacPort
import codes.noa.arc.player.usb.SourceDepth
import codes.noa.arc.player.usb.UsbDacNative
import codes.noa.arc.player.usb.UsbOutput
import codes.noa.arc.player.usb.UsbRoutingAudioSink
import codes.noa.arc.player.usb.UsbStream
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.BeforeClass
import org.junit.Test
import java.io.ByteArrayOutputStream
import java.lang.reflect.Proxy
import java.nio.ByteBuffer
import java.nio.ByteOrder
import kotlin.random.Random

/**
 * The USB DAC driver's pure parts through its real JNI (libarcusb built for this host, Gradle `buildUsbHost`):
 * descriptor parsing on the emulated DACs' real descriptors (tools/usbvm), rate ranges, and the sample packing
 * that decides bit-perfection. Then the Media3 sink against a recording fake of the driver: what reaches the JNI
 * boundary is exactly what the decoder produced. The device side (isochronous streaming, feedback, unplug) is
 * tested in a VM against an emulated UAC gadget: tools/usbvm/README.md.
 */
class UsbDacTest {
    companion object {
        @BeforeClass @JvmStatic fun load() {
            UsbDacNative.loadFrom(System.getProperty("arc.usb.host")!!)
            codes.noa.arc.muse.jni.MuseNative.loadFrom(System.getProperty("arc.muse.host")!!)
        }

        fun hex(s: String) = ByteArray(s.length / 2) { s.substring(2 * it, 2 * it + 2).toInt(16).toByte() }

        /** Linux f_uac2 gadget, high speed, async with feedback, 24-bit, 44.1/48/96/192 kHz (tools/usbvm/descriptors.sh). */
        val UAC2 = hex("09029f000201048001080b00020100200509040000010101200609240100020840000008240a0401030008112402010101000402030000000a03000912240603010f00000000000000000000001" +
            "00c240302010300030403000e070581030600040904010000010220110904010102010220121024010100010100000002030000000006240201031807050405460203082501000000000007058311040004")
        /** Linux f_uac1 gadget, high speed, adaptive, 16-bit, 44.1/48 kHz. */
        val UAC1 = hex("09027b00020104800109040000010101000509240100012b0001010c24020101010002030007060924030201030003080d24060301020300000000000d0705810302000409040100000102000e09040101010102000f072401010101000e2402010202100244ac0080bb0009050409c80004000007250101010100")
    }

    // ---- descriptors ----

    @Test fun parsesUac2() {
        val s = UsbDacNative.nParseConfig(UAC2)
        assertTrue(s, s.startsWith("uac=2 ctrl=0"))
        assertTrue(s, "alt 1.1 ch=2 bits=24 slot=3 pcm=1 raw=0 ep=4 max=582 int=3 sync=1 fb=131 link=1" in s)
        assertTrue(s, "| fu " in s && "vol=1 mute=1" in s)
        assertTrue(s, "| clock 4 kind=10" in s)
    }

    @Test fun parsesUac1() {
        val s = UsbDacNative.nParseConfig(UAC1)
        assertTrue(s, s.startsWith("uac=1 ctrl=0"))
        assertTrue(s, "alt 1.1 ch=2 bits=16 slot=2 pcm=1 raw=0 ep=4 max=200 int=4 sync=2 fb=0 link=1 rates=44100,48000" in s)
        assertTrue(s, "vol=1 mute=1" in s)
    }

    @Test fun rejectsNonAudio() {
        // A configuration with one vendor-specific interface.
        val cfg = hex("090212000101008001" + "090400000 0ff000000".replace(" ", ""))
        assertTrue(UsbDacNative.nParseConfig(cfg).startsWith("error"))
    }

    @Test fun expandsClockRanges() {
        fun le32(v: Int) = byteArrayOf(v.toByte(), (v shr 8).toByte(), (v shr 16).toByte(), (v shr 24).toByte())
        // Discrete (f_uac2: min = max per rate) and one continuous 44.1-96 kHz range with no step.
        val discrete = byteArrayOf(2, 0) + le32(44100) + le32(44100) + le32(0) + le32(192000) + le32(192000) + le32(0)
        assertArrayEquals(intArrayOf(44100, 192000), UsbDacNative.nExpandRates(discrete))
        val cont = byteArrayOf(1, 0) + le32(44100) + le32(96000) + le32(0)
        assertArrayEquals(intArrayOf(44100, 48000, 88200, 96000), UsbDacNative.nExpandRates(cont))
        val stepped = byteArrayOf(1, 0) + le32(48000) + le32(192000) + le32(48000)
        assertArrayEquals(intArrayOf(48000, 96000, 192000), UsbDacNative.nExpandRates(stepped))
    }

    // ---- packing (what the DAC receives) ----

    private fun pack(mode: Int, srcBytes: Int, float: Boolean, bits: Int, slot: Int, src: ByteArray) = UsbDacNative.nPack(mode, 2, srcBytes, float, bits, slot, src)

    @Test fun integerPcmIsUntouched() {
        for (b in listOf(2, 3, 4)) {
            val src = Random(b).nextBytes(4800 * 2 * b)
            assertArrayEquals("$b-byte PCM", src, pack(0, b, false, 0, b, src))
        }
    }

    @Test fun smallerSamplesAreLeftJustified() {
        val src = Random(7).nextBytes(1000 * 2 * 2)
        val out = pack(0, 2, false, 0, 4, src)
        for (i in 0 until 2000) {
            assertEquals(0, out[4 * i].toInt()); assertEquals(0, out[4 * i + 1].toInt())
            assertEquals(src[2 * i], out[4 * i + 2]); assertEquals(src[2 * i + 1], out[4 * i + 3])
        }
    }

    @Test fun floatFromAndroidFlacGoesBackToExactIntegers() {
        // Android's FLAC decoder: float_from_i32(x << (32 - bits)) = x / 2^(bits-1). Every 24-bit value must come back.
        for (bits in listOf(16, 24)) {
            val n = 1 shl 16
            val r = Random(bits)
            val ints = IntArray(n * 2) { i -> when (i) { 0 -> -(1 shl (bits - 1)); 1 -> (1 shl (bits - 1)) - 1; else -> r.nextInt(-(1 shl (bits - 1)), 1 shl (bits - 1)) } }
            val f = ByteBuffer.allocate(ints.size * 4).order(ByteOrder.LITTLE_ENDIAN)
            ints.forEach { f.putFloat((it.toDouble() / (1 shl (bits - 1))).toFloat()) }
            val out = pack(0, 4, true, bits, 3, f.array())
            for (i in ints.indices) {
                val w = (out[3 * i].toInt() and 0xff) or ((out[3 * i + 1].toInt() and 0xff) shl 8) or (out[3 * i + 2].toInt() shl 16)
                assertEquals("$bits-bit sample $i", ints[i], w shr (24 - bits))
            }
        }
    }

    @Test fun dopFramesAlternateMarkersAndCarryTheDsdBytes() {
        val dsd = Random(64).nextBytes(4 * 1000)   // [L0 R0 L1 R1] per DoP frame
        val out = pack(1, 2, false, 0, 3, dsd)
        for (k in 0 until 1000) for (c in 0 until 2) {
            val w = 6 * k + 3 * c
            assertEquals((if (k % 2 == 0) 0x05 else 0xFA).toByte(), out[w + 2])
            assertEquals(dsd[4 * k + c], out[w + 1])       // older byte in the middle
            assertEquals(dsd[4 * k + 2 + c], out[w])       // newer byte at the bottom
        }
        val dcs = pack(2, 2, false, 0, 4, dsd)
        for (k in 0 until 1000) for (c in 0 until 2) {
            val w = 8 * k + 4 * c
            assertEquals(0.toByte(), dcs[w]); assertEquals(0xAA.toByte(), dcs[w + 3])
        }
    }

    // ---- DacInfo ----

    private val info = DacInfo(0x1209, 0x10ad, 2, true, "Loom Test", "Loom UAC2 Test DAC", volume = true, volMin = -25600, volMax = 0, volRes = 256,
        alts = listOf(DacAlt(1, 1, 2, 24, 3, true, sync = 1, rates = listOf(44100, 48000, 96000, 192000))))

    @Test fun dacInfoDecidesWhatPlaysBitPerfect() {
        val parsed = DacInfo.parse("""{"vid":4617,"pid":4269,"uac":2,"highSpeed":true,"manufacturer":"Loom Test","product":"Loom UAC2 Test DAC","serial":"usbvm",""" +
            """"volume":true,"mute":true,"volMin":-25600,"volMax":0,"volRes":256,"alts":[{"iface":1,"alt":1,"channels":2,"bits":24,"subslot":3,"pcm":true,"raw":false,"sync":1,"rates":[44100,48000,96000,192000]}]}""")
        assertEquals(info.copy(serial = "usbvm", mute = true), parsed)
        assertEquals("USB Audio 2.0", parsed.versionLabel)
        assertTrue(parsed.supportsPcm(96000, 2, 24)); assertTrue(parsed.supportsPcm(44100, 2, 16))
        assertFalse(parsed.supportsPcm(96000, 2, 32))   // never truncated
        assertFalse(parsed.supportsPcm(88200, 2, 16))   // rate not listed: not bit-perfect, MUSE resamples it for the DAC
        assertFalse(parsed.supportsDop(176400, 2)); assertTrue(parsed.supportsDop(192000, 2))
    }

    // ---- the sink: decoder output to the driver ----

    /** Records what the sink hands the driver; "plays" whatever is written when [playAll] runs. */
    private class FakePort(val capacity: Int = 1 shl 20, var refuse: Int = 0) : DacPort {
        val bytes = ByteArrayOutputStream()
        val configs = mutableListOf<List<Any>>()
        var written = 0L; var played = 0L; var lost = false; var frameBytes = 1
        val modes = mutableListOf<Int>()
        override fun configure(rate: Int, channels: Int, srcBytes: Int, srcFloat: Boolean, srcBits: Int, mode: Int): String? {
            configs += listOf(rate, channels, srcBytes, srcFloat, srcBits); modes += mode
            if (refuse > 0) { refuse--; return "refused" }
            frameBytes = channels * srcBytes; written = 0; played = 0; return null
        }
        override fun active() = intArrayOf(1, 1, 24, 3, 1)
        override fun write(b: ByteBuffer): Int {
            val room = (capacity - (written - played) * frameBytes).toInt().coerceAtLeast(0)
            val n = minOf(b.remaining(), room) / frameBytes * frameBytes
            val tmp = ByteArray(n); b.duplicate().get(tmp); bytes.write(tmp)
            written += n / frameBytes
            return n
        }
        fun playAll() { played = written }
        override fun play() {}
        override fun pause() {}
        override fun flush() { written = 0; played = 0 }
        override fun endOfStream(on: Boolean) {}
        override fun played() = played
        override fun written() = written
        override fun capacity() = capacity.toLong()
        override fun lost() = lost
        override fun setVolumeLevel(level: Float) = true
        var inexact = 0L
        override fun inexact() = inexact
        override fun close() {}
    }

    private class FakeUsb(var dac: ActiveDac?) : UsbOutput {
        var stream: UsbStream? = null
        var error: String? = null
        override fun reportError(msg: String) { error = msg }
        override fun current() = dac?.takeIf { !it.lost }
        override fun reportStream(s: UsbStream?) { stream = s }
    }

    /**
     * The default sink as a recorder: every call is logged, PCM buffers are kept. With [chunk] > 0 it takes at most that
     * many bytes per call and returns false until a buffer is all taken, as DefaultAudioSink does when its AudioTrack is
     * full; like DefaultAudioSink it then wants that same buffer back (`checkArgument(inputBuffer == null || buffer ==
     * inputBuffer)`), and a new configuration while it holds one would apply to the rest of that buffer, so both throw.
     */
    private class Recorder(val chunk: Int = 0) {
        val calls = mutableListOf<String>()
        val bytes = ByteArrayOutputStream()
        val pts = mutableListOf<Long>()
        /** What was written per configuration: (PCM encoding, bytes). */
        val segments = mutableListOf<Pair<Int, ByteArrayOutputStream>>()
        var held: ByteBuffer? = null
        var heldPts = 0L
        val sink: AudioSink = Proxy.newProxyInstance(AudioSink::class.java.classLoader, arrayOf(AudioSink::class.java)) { _, m, args ->
            calls += m.name
            when (m.name) {
                "handleBuffer" -> {
                    val b = args[0] as ByteBuffer
                    require(held == null || held === b) { "DefaultAudioSink: handleBuffer with another buffer while it holds one" }
                    require(held == null || args[1] as Long == heldPts) { "a buffer handed again must keep its first time (${args[1]} vs $heldPts)" }
                    if (held == null) heldPts = args[1] as Long
                    val n = if (chunk > 0) minOf(chunk, b.remaining()) else b.remaining()
                    val t = ByteArray(n); b.get(t); bytes.write(t); segments.lastOrNull()?.second?.write(t)
                    if (held == null) pts += args[1] as Long
                    held = if (b.hasRemaining()) b else null
                    !b.hasRemaining()
                }
                "configure" -> {
                    check(held == null) { "DefaultAudioSink: configured while it holds a buffer" }
                    segments += (args[0] as Format).pcmEncoding to ByteArrayOutputStream(); null
                }
                "flush", "reset" -> { held = null; null }
                "getFormatSupport" -> AudioSink.SINK_FORMAT_SUPPORTED_WITH_TRANSCODING
                "supportsFormat", "isEnded" -> true
                "hasPendingData" -> held != null
                "getSkipSilenceEnabled" -> false
                "getCurrentPositionUs", "getAudioTrackBufferSizeUs" -> 0L
                else -> null
            }
        } as AudioSink
    }

    private fun pcm(rate: Int, enc: Int, ch: Int = 2, delay: Int = 0, padding: Int = 0) = Format.Builder().setSampleMimeType(MimeTypes.AUDIO_RAW)
        .setSampleRate(rate).setChannelCount(ch).setPcmEncoding(enc).setEncoderDelay(delay).setEncoderPadding(padding).build()

    /** MUSE settings for the sink, changeable mid-stream. */
    private class Host(var s: codes.noa.arc.proto.DspSettings = codes.noa.arc.proto.DspSettings.DEFAULT) : codes.noa.arc.player.usb.MuseHost {
        var plan: codes.noa.arc.player.muse.MusePlan? = null
        override fun settings(out: codes.noa.arc.player.muse.OutputCaps) = s
        override fun loudness(item: androidx.media3.common.MediaItem?): codes.noa.arc.player.muse.Loudness? = null
        override fun dsdStrategy() = "dop"
        override var generation = 0L
        override fun report(plan: codes.noa.arc.player.muse.MusePlan?, out: codes.noa.arc.player.muse.OutputCaps?) { this.plan = plan }
    }

    private fun setup(depth: SourceDepth = SourceDepth(), host: Host = Host(), dacInfo: DacInfo? = info, refuse: Int = 0,
                      chunk: Int = 0): Triple<UsbRoutingAudioSink, FakePort, Pair<FakeUsb, Recorder>> {
        val port = FakePort(refuse = refuse)
        val usb = FakeUsb(dacInfo?.let { ActiveDac("/dev/bus/usb/001/002", it, port, null, 1) })
        val rec = Recorder(chunk)
        return Triple(UsbRoutingAudioSink(rec.sink, usb, depth, host), port, usb to rec)
    }

    /** Feeds [data] like a renderer: the same buffer comes back until the sink takes it all. */
    private fun UsbRoutingAudioSink.feed(data: ByteArray, port: FakePort, ptsUs: Long = 0) {
        val b = ByteBuffer.allocateDirect(data.size).order(ByteOrder.nativeOrder()); b.put(data); b.flip()
        var guard = 0
        while (!handleBuffer(b, ptsUs, 1)) { port.playAll(); check(++guard < 100_000) }
    }

    @Test fun pcmReachesTheDriverByteForByte() {
        for (enc in listOf(C.ENCODING_PCM_16BIT, C.ENCODING_PCM_24BIT)) {
            val (sink, port, _) = setup()
            assertEquals(AudioSink.SINK_FORMAT_SUPPORTED_DIRECTLY, sink.getFormatSupport(pcm(96000, enc)))
            sink.configure(pcm(96000, enc), 0, null); sink.play()
            val data = Random(enc).nextBytes(9600 * 2 * Util.getByteDepth(enc))
            sink.feed(data, port)
            assertEquals(listOf<Any>(96000, 2, Util.getByteDepth(enc), false, Util.getByteDepth(enc) * 8), port.configs.single())
            assertArrayEquals("encoding $enc", data, port.bytes.toByteArray())
        }
    }

    @Test fun deeperThanTheDacIsDitheredOnTheDac() {
        // 5a: a 32-bit stream on a 24-bit DAC plays on the DAC, reduced to 24 bits with TPDF dither, never on the phone.
        val (sink, port, p) = setup()
        sink.configure(pcm(96000, C.ENCODING_PCM_32BIT), 0, null); sink.play()
        val data = ByteArray(9600 * 8).also { java.nio.ByteBuffer.wrap(it).order(ByteOrder.LITTLE_ENDIAN).asIntBuffer().let { b -> for (i in 0 until 9600 * 2) b.put(i, (i * 104729) shl 8) } }
        sink.feed(data, port)
        sink.playToEndOfStream(); port.playAll()
        assertEquals(listOf<Any>(96000, 2, 3, false, 24), port.configs.single())
        assertEquals(9600 * 6, port.bytes.size())
        assertFalse("handleBuffer" in p.second.calls)
        // 24-bit content in a 32-bit container: the top 24 bits come through within the dither (+-1 LSB).
        val out = port.bytes.toByteArray()
        val ib = java.nio.ByteBuffer.wrap(data).order(ByteOrder.LITTLE_ENDIAN)
        for (i in 0 until 2000) {
            val want = ib.getInt(4 * i) shr 8
            val got = ((out[3 * i].toInt() and 0xff) or ((out[3 * i + 1].toInt() and 0xff) shl 8) or (out[3 * i + 2].toInt() shl 16))
            assertTrue("sample $i: $got vs $want", kotlin.math.abs(got - want) <= 1)
        }
    }

    @Test fun aRateTheDacLacksIsResampledForIt() {
        val (sink, port, p) = setup()
        assertEquals(AudioSink.SINK_FORMAT_SUPPORTED_DIRECTLY, sink.getFormatSupport(pcm(88200, C.ENCODING_PCM_16BIT)))
        sink.configure(pcm(88200, C.ENCODING_PCM_16BIT), 0, null); sink.play()
        sink.feed(ByteArray(88200 * 4), port)       // 1 s
        sink.playToEndOfStream(); port.playAll()
        // For compatibility: 88.2 kHz isn't listed and the 44.1 family has only 44.1 below it, so the next rate up: 96 kHz.
        assertEquals(listOf<Any>(96000, 2, 3, false, 24), port.configs.single())
        assertEquals(96000.0, port.bytes.size() / 6.0, 2.0)
        assertFalse("handleBuffer" in p.second.calls)
        assertTrue(p.first.stream!!.let { !it.bitPerfect })
    }

    @Test fun everyBlockOffIsBitPerfectWithMuseLoaded() {
        val host = Host()
        val (sink, port, _) = setup(host = host)
        sink.configure(pcm(48000, C.ENCODING_PCM_24BIT), 0, null); sink.play()
        val data = Random(11).nextBytes(4800 * 6)
        sink.feed(data, port)
        assertArrayEquals(data, port.bytes.toByteArray())
        assertNull(host.plan)
    }

    @Test fun eqRunsInFrontOfTheDacAndFollowsSettingChanges() {
        val host = Host(codes.noa.arc.proto.DspSettings(peq = codes.noa.arc.proto.ParametricEqSettings(true, 0.0,
            listOf(codes.noa.arc.proto.EqBand("peak_dip", true, 1000, 6.0)))))
        val (sink, port, _) = setup(host = host)
        sink.configure(pcm(48000, C.ENCODING_PCM_16BIT), 0, null); sink.play()
        val data = Random(12).nextBytes(4800 * 4)
        sink.feed(data, port)
        assertEquals(listOf<Any>(48000, 2, 3, false, 24), port.configs.single())
        assertTrue(host.plan!!.stages.map { it.type }.containsAll(listOf("headroom_management", "parametric_eq", "dither")))
        // Crossfeed added mid-stream: same wire format, so the chain is swapped without a new DAC setup.
        host.s = host.s.copy(crossfeed = codes.noa.arc.proto.CrossfeedSettings(true)); host.generation++
        sink.feed(Random(13).nextBytes(4800 * 4), port, 100_000)
        assertEquals(1, port.configs.size)
        assertTrue(host.plan!!.stages.any { it.type == "crossfeed" })
        // Everything off again: bit-perfect needs another wire format (16-bit), so the DAC is set up again after a drain.
        host.s = codes.noa.arc.proto.DspSettings.DEFAULT; host.generation++
        val b = ByteBuffer.allocateDirect(4800 * 4)
        var guard = 0
        while (!sink.handleBuffer(b, 200_000, 1)) { port.playAll(); check(++guard < 100) }
        assertEquals(listOf<Any>(48000, 2, 2, false, 16), port.configs.last())
    }

    @Test fun dsdGoesToTheDacAsDopOrIsConverted() {
        val dsd = Format.Builder().setSampleMimeType(codes.noa.arc.player.muse.MIME_DSD).setSampleRate(2822400).setChannelCount(2).build()
        // This DAC lists 192k but not 176.4k: no DoP, so DSD to PCM (176.4 kHz), then up to the next listed rate, 192 kHz.
        val (sink, port, _) = setup()
        assertEquals(AudioSink.SINK_FORMAT_SUPPORTED_DIRECTLY, sink.getFormatSupport(dsd))
        sink.configure(dsd, 0, null); sink.play()
        sink.feed(ByteArray(35280 * 2) { 0x69 }, port)
        assertEquals(listOf<Any>(192000, 2, 3, false, 24), port.configs.single())
        // A DAC with 176.4k 24-bit: DoP, the bytes reach the driver untouched in mode 1.
        val dop = info.copy(alts = listOf(DacAlt(1, 1, 2, 24, 3, true, sync = 1, rates = listOf(44100, 176400))))
        val (s2, p2, _) = setup(dacInfo = dop)
        s2.configure(dsd, 0, null); s2.play()
        val bytes = Random(14).nextBytes(3528 * 2)
        s2.feed(bytes, p2)
        assertEquals(listOf<Any>(176400, 2, 2, false, 0), p2.configs.single())
        assertEquals(1, p2.modes.single())
        assertArrayEquals(bytes, p2.bytes.toByteArray())
    }

    @Test fun aRefusedFormatIsConvertedNotSentToThePhone() {
        val (sink, port, p) = setup(refuse = 1)
        sink.configure(pcm(48000, C.ENCODING_PCM_16BIT), 0, null); sink.play()
        sink.feed(ByteArray(480 * 4), port)
        // First the stream as is (refused), then MUSE's version for the DAC: 24-bit at the same rate.
        assertEquals(listOf<Any>(48000, 2, 2, false, 16), port.configs[0])
        assertEquals(listOf<Any>(48000, 2, 3, false, 24), port.configs[1])
        assertFalse("handleBuffer" in p.second.calls)
        // Refused twice: the error shows (and only then the default output plays).
        val (s2, p2, q2) = setup(refuse = 2)
        s2.configure(pcm(48000, C.ENCODING_PCM_16BIT), 0, null); s2.play()
        s2.feed(ByteArray(480 * 4), p2)
        assertTrue(q2.first.error!!.contains("refused"))
    }

    @Test fun depthIsPickedPerRate() {
        // 44.1k only at 16-bit, 96k at 24-bit: a 24-bit 44.1k stream is dithered to 16 (not sent as 24 to an alt that can't).
        val two = info.copy(alts = listOf(DacAlt(1, 1, 2, 16, 2, true, sync = 1, rates = listOf(44100)), DacAlt(1, 2, 2, 24, 3, true, sync = 1, rates = listOf(96000))))
        val (sink, port, _) = setup(dacInfo = two)
        sink.configure(pcm(44100, C.ENCODING_PCM_24BIT), 0, null); sink.play()
        sink.feed(ByteArray(441 * 6), port)
        assertEquals(listOf<Any>(44100, 2, 2, false, 16), port.configs.single())
    }

    @Test fun defaultRouteTimestampsFollowItemTransitions() {
        val host = Host(codes.noa.arc.proto.DspSettings(crossfeed = codes.noa.arc.proto.CrossfeedSettings(true)))
        val (sink, port, p) = setup(host = host, dacInfo = null)
        sink.configure(pcm(48000, C.ENCODING_PCM_16BIT), 0, null); sink.play()
        sink.feed(ByteArray(4800 * 4), port, 0)
        // Gapless next item (same format and settings: the chain keeps running), which says it starts at 7 s.
        sink.configure(pcm(48000, C.ENCODING_PCM_16BIT), 0, null)
        sink.handleDiscontinuity()
        sink.feed(ByteArray(4800 * 4), port, 7_000_000)
        val rec = p.second
        assertEquals(0L, rec.pts.first())
        assertEquals(7_000_000L, rec.pts.last())
        assertEquals(1, rec.calls.count { it == "configure" })
    }

    @Test fun museRunsInFrontOfTheDefaultSink() {
        val host = Host(codes.noa.arc.proto.DspSettings(crossfeed = codes.noa.arc.proto.CrossfeedSettings(true)))
        val (sink, port, p) = setup(host = host, dacInfo = null)
        sink.configure(pcm(44100, C.ENCODING_PCM_16BIT), 0, null); sink.play()
        sink.feed(ByteArray(4410 * 4) { 3 }, port)
        val rec = p.second
        assertTrue(rec.calls.containsAll(listOf("configure", "handleBuffer")))
        assertEquals(4410 * 8, rec.bytes.size())          // float stereo out
        assertTrue(host.plan!!.stages.any { it.type == "crossfeed" })
    }

    @Test fun floatGoesToTheDriverWithTheSourceDepth() {
        val depth = SourceDepth().apply { pcmEncoding = C.ENCODING_PCM_24BIT }
        val (sink, port, _) = setup(depth)
        assertEquals(AudioSink.SINK_FORMAT_SUPPORTED_DIRECTLY, sink.getFormatSupport(pcm(48000, C.ENCODING_PCM_FLOAT)))
        sink.configure(pcm(48000, C.ENCODING_PCM_FLOAT), 0, null); sink.play()
        val data = Random(3).nextBytes(4800 * 8)
        sink.feed(data, port)
        assertEquals(listOf<Any>(48000, 2, 4, true, 24), port.configs.single())
        assertArrayEquals(data, port.bytes.toByteArray())
    }

    @Test fun gaplessSameFormatKeepsTheStreamAndTrimsDelay() {
        val (sink, port, _) = setup()
        sink.configure(pcm(44100, C.ENCODING_PCM_24BIT), 0, null); sink.play()
        val a = Random(1).nextBytes(441 * 6); sink.feed(a, port, 0)
        // Next item, same format, 3 frames of encoder delay: no new DAC setup, the delay frames are dropped.
        sink.configure(pcm(44100, C.ENCODING_PCM_24BIT, delay = 3), 0, null)
        val b = Random(2).nextBytes(441 * 6); sink.feed(b, port, 10_000)
        assertEquals(1, port.configs.size)
        assertArrayEquals(a + b.copyOfRange(3 * 6, b.size), port.bytes.toByteArray())
    }

    @Test fun paddingIsDroppedBetweenTracksOnTheDacAndBehindMuse() {
        // Two lossy tracks: the first one's encoder padding must not play between them.
        val (sink, port, _) = setup()
        sink.configure(pcm(44100, C.ENCODING_PCM_24BIT, padding = 5), 0, null); sink.play()
        val a = Random(1).nextBytes(441 * 6); sink.feed(a, port, 0)
        sink.configure(pcm(44100, C.ENCODING_PCM_24BIT, delay = 3), 0, null)
        val b = Random(2).nextBytes(441 * 6); sink.feed(b, port, 10_000)
        assertArrayEquals(a.copyOf(a.size - 5 * 6) + b.copyOfRange(3 * 6, b.size), port.bytes.toByteArray())
        // The same with MUSE in front of the phone's output: the frames that come out are the frames that count.
        val host = Host(codes.noa.arc.proto.DspSettings.DEFAULT.copy(crossfeed = codes.noa.arc.proto.CrossfeedSettings(enabled = true)))
        val (s2, p2, q) = setup(host = host, dacInfo = null)
        s2.configure(pcm(44100, C.ENCODING_PCM_16BIT, padding = 5), 0, null); s2.play()
        s2.feed(ByteArray(441 * 4) { 1 }, p2, 0)
        s2.configure(pcm(44100, C.ENCODING_PCM_16BIT, delay = 3), 0, null)
        s2.feed(ByteArray(441 * 4) { 1 }, p2, 10_000); s2.playToEndOfStream()
        assertEquals((441 - 5 + 441 - 3) * 8, q.second.bytes.size())
    }

    @Test fun formatChangeDrainsThenReconfigures() {
        val (sink, port, _) = setup()
        sink.configure(pcm(44100, C.ENCODING_PCM_16BIT), 0, null); sink.play()
        sink.feed(ByteArray(441 * 4) { 1 }, port)
        sink.configure(pcm(96000, C.ENCODING_PCM_24BIT), 0, null)
        val b = ByteBuffer.allocateDirect(960 * 6)
        assertFalse("waits for the 44.1 kHz stream to play out", sink.handleBuffer(b, 0, 1))
        port.playAll()
        assertTrue(sink.handleBuffer(b, 0, 1))
        assertEquals(listOf(44100, 96000), port.configs.map { it[0] })
    }

    @Test fun monoIsDoubledForAStereoDac() {
        val (sink, port, _) = setup()
        sink.configure(pcm(48000, C.ENCODING_PCM_16BIT, ch = 1), 0, null); sink.play()
        val m = Random(5).nextBytes(480 * 2)
        sink.feed(m, port)
        val out = port.bytes.toByteArray()
        for (i in 0 until 480) for (c in 0 until 2) { assertEquals(m[2 * i], out[4 * i + 2 * c]); assertEquals(m[2 * i + 1], out[4 * i + 2 * c + 1]) }
    }

    @Test fun unplugContinuesOnThePhone() {
        val (sink, port, p) = setup()
        val (usb, rec) = p
        sink.configure(pcm(48000, C.ENCODING_PCM_24BIT), 0, null); sink.play()
        sink.feed(ByteArray(480 * 6) { 9 }, port)
        port.lost = true
        usb.dac = null
        val after = ByteArray(480 * 6) { 7 }
        sink.feed(after, port, 10_000)
        assertTrue(rec.calls.containsAll(listOf("configure", "play", "handleBuffer")))
        assertArrayEquals(after, rec.bytes.toByteArray())
        assertEquals(null, usb.stream)
    }

    @Test fun positionReanchorsAtItemTransitions() {
        val (sink, port, _) = setup()
        sink.configure(pcm(48000, C.ENCODING_PCM_16BIT), 0, null); sink.play()
        sink.feed(ByteArray(4800 * 4), port, 0)            // 100 ms
        sink.handleDiscontinuity()
        sink.feed(ByteArray(4800 * 4), port, 5_000_000)    // the next item says it starts at 5 s
        port.played = 4800 + 2400
        assertEquals(5_050_000L, sink.getCurrentPositionUs(false))
    }

    @Test fun inexactFloatIsNotCalledBitPerfect() {
        val depth = SourceDepth().apply { pcmEncoding = C.ENCODING_PCM_24BIT }
        val (sink, port, p) = setup(depth)
        sink.configure(pcm(48000, C.ENCODING_PCM_FLOAT), 0, null); sink.play()
        sink.feed(ByteArray(480 * 8), port)
        assertTrue(p.first.stream!!.bitPerfect)
        port.inexact = 3
        sink.feed(ByteArray(480 * 8), port)
        assertFalse(p.first.stream!!.bitPerfect)
    }

    @Test fun positionCountsFramesPlayedOnTheDac() {
        val (sink, port, _) = setup()
        sink.configure(pcm(48000, C.ENCODING_PCM_16BIT), 0, null); sink.play()
        sink.feed(ByteArray(4800 * 4), port, 2_000_000)
        port.played = 2400
        assertEquals(2_000_000L + 50_000L, sink.getCurrentPositionUs(false))
    }

    // ---- the default route while DefaultAudioSink takes buffers in parts ----

    private val crossfeed = codes.noa.arc.proto.DspSettings(crossfeed = codes.noa.arc.proto.CrossfeedSettings(true))

    /** Hands [b] once (DefaultAudioSink takes a part of it), then again until it is all taken. Returns the calls it took. */
    private fun UsbRoutingAudioSink.finish(b: ByteBuffer, ptsUs: Long): Int {
        var n = 1
        while (!handleBuffer(b, ptsUs, 1)) check(++n < 100_000)
        return n
    }

    private fun direct(data: ByteArray): ByteBuffer = ByteBuffer.allocateDirect(data.size).order(ByteOrder.nativeOrder()).put(data).also { it.flip() }

    /** 16-bit stereo sine, both channels the same, frames [from] until [from] + [frames]. */
    private fun sine16(from: Int, frames: Int, rate: Int = 44100, hz: Double = 441.0): ByteArray {
        val b = ByteBuffer.allocate(frames * 4).order(ByteOrder.LITTLE_ENDIAN)
        for (i in from until from + frames) { val v = kotlin.math.round(0.5 * 32767 * kotlin.math.sin(2 * Math.PI * hz * i / rate)).toInt().toShort(); b.putShort(v); b.putShort(v) }
        return b.array()
    }

    @Test fun museOnMidTrackWaitsForTheBufferDefaultAudioSinkHolds() {
        val host = Host()
        val (sink, _, p) = setup(host = host, dacInfo = null, chunk = 1000)
        val rec = p.second
        sink.configure(pcm(44100, C.ENCODING_PCM_16BIT), 0, null); sink.play()
        val a = direct(sine16(0, 4410))
        assertFalse("DefaultAudioSink took a part", sink.handleBuffer(a, 0, 1))
        assertTrue(rec.held === a)
        // Crossfeed on now (the DSP tab), while DefaultAudioSink holds the rest of [a].
        host.s = crossfeed; host.generation++
        sink.finish(a, 0)
        assertEquals("[a] went whole to the output it started on", listOf(C.ENCODING_PCM_16BIT), rec.segments.map { it.first })
        assertArrayEquals(sine16(0, 4410), rec.segments[0].second.toByteArray())
        // MUSE from the next buffer on: DefaultAudioSink set up again for MUSE's float.
        sink.finish(direct(sine16(4410, 4410)), 100_000)
        assertEquals(listOf(C.ENCODING_PCM_16BIT, C.ENCODING_PCM_FLOAT), rec.segments.map { it.first })
        assertTrue(host.plan!!.stages.any { it.type == "crossfeed" })
        assertEquals(4410 * 8, rec.segments[1].second.size())
    }

    @Test fun museOffMidTrackWaitsForTheBufferDefaultAudioSinkHolds() {
        val host = Host(crossfeed)
        val (sink, _, p) = setup(host = host, dacInfo = null, chunk = 1000)
        val rec = p.second
        sink.configure(pcm(44100, C.ENCODING_PCM_16BIT), 0, null); sink.play()
        val a = direct(sine16(0, 4410))
        assertFalse(sink.handleBuffer(a, 0, 1))
        assertTrue("MUSE's output is held", rec.held != null && rec.held !== a)
        host.s = codes.noa.arc.proto.DspSettings.DEFAULT; host.generation++
        sink.finish(a, 0)
        val next = sine16(4410, 4410)
        sink.finish(direct(next), 100_000)
        assertEquals(listOf(C.ENCODING_PCM_FLOAT, C.ENCODING_PCM_16BIT), rec.segments.map { it.first })
        assertEquals("all of [a] through MUSE, its tail included", 4410 * 8, rec.segments[0].second.size())
        assertArrayEquals("then bit-perfect again", next, rec.segments[1].second.toByteArray())
        assertNull(host.plan)
    }

    @Test fun settingsChangeMidTrackOnTheDefaultRoute() {
        val host = Host(crossfeed)
        val (sink, _, p) = setup(host = host, dacInfo = null, chunk = 1000)
        val rec = p.second
        sink.configure(pcm(44100, C.ENCODING_PCM_16BIT), 0, null); sink.play()
        val a = direct(sine16(0, 4410))
        assertFalse(sink.handleBuffer(a, 0, 1))
        // Another crossfeed level and an EQ: same output format, so the chain is swapped in place, no new configuration.
        host.s = codes.noa.arc.proto.DspSettings(crossfeed = codes.noa.arc.proto.CrossfeedSettings(true, -9.0),
            peq = codes.noa.arc.proto.ParametricEqSettings(true, -2.0, emptyList())); host.generation++
        sink.finish(a, 0)
        sink.finish(direct(sine16(4410, 4410)), 100_000)
        assertEquals(listOf(C.ENCODING_PCM_FLOAT), rec.segments.map { it.first })
        assertEquals(2 * 4410 * 8, rec.segments[0].second.size())
        assertTrue(host.plan!!.stages.any { it.type == "parametric_eq" })
        // Times: one per buffer handed (the fake checks that a buffer handed again keeps its first time), rising.
        assertEquals(rec.pts.sorted(), rec.pts)
    }

    @Test fun gaplessNextItemWhileMuseOutputIsHeld() {
        val host = Host(crossfeed)
        val (sink, _, p) = setup(host = host, dacInfo = null, chunk = 1000)
        val rec = p.second
        sink.configure(pcm(44100, C.ENCODING_PCM_16BIT), 0, null); sink.play()
        sink.finish(direct(sine16(0, 4410)), 0)
        // The next item, same format and settings (the chain keeps running): its first buffer is taken in parts too.
        sink.configure(pcm(44100, C.ENCODING_PCM_16BIT), 0, null); sink.handleDiscontinuity()
        val b = direct(sine16(4410, 4410))
        assertFalse(sink.handleBuffer(b, 100_000, 1))
        sink.finish(b, 100_000)
        sink.playToEndOfStream()
        assertEquals(1, rec.calls.count { it == "configure" })
        assertEquals(2 * 4410 * 8, rec.segments[0].second.size())
    }

    @Test fun aSineStaysContinuousThroughMuseOffThenOn() {
        // A gain-only chain (EQ at -6 dB, no bands): the output is the input times a constant, so any dropped or repeated
        // frame shows as a jump in phase. The switch happens while DefaultAudioSink holds a buffer.
        val host = Host()
        val (sink, _, p) = setup(host = host, dacInfo = null, chunk = 1500)
        val rec = p.second
        sink.configure(pcm(44100, C.ENCODING_PCM_16BIT), 0, null); sink.play()
        val per = 1024; var at = 0
        repeat(5) { sink.finish(direct(sine16(at, per)), at * 1_000_000L / 44100); at += per }
        val mid = direct(sine16(at, per))
        assertFalse(sink.handleBuffer(mid, at * 1_000_000L / 44100, 1))
        host.s = codes.noa.arc.proto.DspSettings(peq = codes.noa.arc.proto.ParametricEqSettings(true, -6.0, emptyList())); host.generation++
        sink.finish(mid, at * 1_000_000L / 44100); at += per
        repeat(10) { sink.finish(direct(sine16(at, per)), at * 1_000_000L / 44100); at += per }
        sink.playToEndOfStream()
        assertEquals(listOf(C.ENCODING_PCM_16BIT, C.ENCODING_PCM_FLOAT), rec.segments.map { it.first })
        val ints = ByteBuffer.wrap(rec.segments[0].second.toByteArray()).order(ByteOrder.LITTLE_ENDIAN).asShortBuffer()
        val floats = ByteBuffer.wrap(rec.segments[1].second.toByteArray()).order(ByteOrder.nativeOrder()).asFloatBuffer()
        val n0 = ints.remaining() / 2; val n1 = floats.remaining() / 2
        assertEquals("every frame once, the gain-only chain adds no latency", at, n0 + n1)
        assertArrayEquals(sine16(0, n0), rec.segments[0].second.toByteArray())
        val want = ShortArray(n1) { ByteBuffer.wrap(sine16(n0 + it, 1)).order(ByteOrder.LITTLE_ENDIAN).getShort(0) }
        // The chain's gain, measured, then every frame against the continued sine (left and right).
        var num = 0.0; var den = 0.0
        for (i in 0 until n1) { val e = want[i] / 32768.0; num += floats.get(2 * i) * e; den += e * e }
        val g = num / den
        assertTrue("gain $g", g in 0.2..0.8)
        for (i in 0 until n1) for (c in 0 until 2) {
            val d = kotlin.math.abs(floats.get(2 * i + c) - g * want[i] / 32768.0)
            assertTrue("frame ${n0 + i} ch $c off by $d", d < 1e-4)
        }
    }
}
