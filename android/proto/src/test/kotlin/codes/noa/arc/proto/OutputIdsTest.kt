package codes.noa.arc.proto

import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/** MUSE output ids as ARC on Android makes them, and which preset an output gets (docs/arc-protocol.md 19.4 "Output ids"). */
class OutputIdsTest {
    private val profile = "p1"
    private fun synced(id: String, forDevice: String, name: String = "Synced") =
        DspPreset(id, name, "earbuds", "2026-12-01T00:00:00.000000Z", 1, profile, DspSettings.DEFAULT, null, 0, false, forDevice)

    @Test fun androidRoutesUseTheProductName() {
        val bt = ArcOutputs.androidRoute(8, "AirPods Pro", "aa:bb:cc:dd:ee:ff", "Mina's AirPods", carConnected = false, tablet = false)
        assertEquals("AirPods Pro", bt.id)
        assertEquals("Mina's AirPods", bt.name)
        assertEquals("bluetooth", bt.type)
        assertEquals(listOf("AA:BB:CC:DD:EE:FF-tacl"), bt.aliases)
        // Android hides the address from apps without BLUETOOTH_CONNECT: nothing to match an iPhone's preset with.
        assertTrue(ArcOutputs.androidRoute(8, "AirPods Pro", "XX:XX:XX:XX:EE:FF", null, false, false).aliases.isEmpty())
        assertEquals("AirPods Pro", ArcOutputs.androidRoute(26, "AirPods Pro", null, null, false, false).name)
        // RouteTypes.hostAppDeviceType -> AudioOutputDeviceType.
        assertEquals("speaker", ArcOutputs.androidRoute(21, "Bus", null, null, false, false).type)
        assertEquals("headphones", ArcOutputs.androidRoute(22, "USB-Audio - DAC", null, null, false, false).type)
        assertEquals("genericUSB", ArcOutputs.androidRoute(11, "USB-Audio - DAC", null, null, false, false).type)
        assertEquals("hdmi", ArcOutputs.androidRoute(29, "TV", null, null, false, false).type)
        val phone = ArcOutputs.androidRoute(2, "SM-F971N", null, null, false, false)
        assertEquals("SM-F971N" to "internal", phone.id to phone.type)
        assertEquals("tablet", ArcOutputs.androidRoute(2, "SM-X910", null, null, false, true).type)
        // Android Auto: the remote submix route while the car is connected.
        val car = ArcOutputs.androidRoute(25, "remote_submix", null, null, carConnected = true, tablet = false)
        assertEquals(Triple("Android Auto", "Android Auto", "car"), Triple(car.id, car.name, car.type))
        assertEquals("internal", ArcOutputs.androidRoute(25, "remote_submix", null, null, carConnected = false, tablet = false).type)
        // ARC's own USB driver: decimal vendor:product.
        assertEquals("4617:4269", ArcOutputs.usbDriver(0x1209, 0x10ad, "Loom Test DAC").id)
    }

    @Test fun anIphoneBluetoothPresetSelectsItselfForTheSameAddress() {
        val p = MusePresets(MuseStore(presets = listOf(synced("ios", "AA:BB:CC:DD:EE:FF-tacl"), synced("other", "11:22:33:44:55:66-tacl"))))
        val out = ArcOutputs.androidRoute(8, "AirPods Pro", "aa:bb:cc:dd:ee:ff", null, false, false)
        assertEquals("ios", p.presetFor(profile, out).dspPresetId)
        // Remembered for the output from then on, under ARC's id.
        assertEquals("ios", p.store.byOutput["$profile|AirPods Pro"])
        // An Android-made preset (ARC's own id) wins over the iPhone's for the same device.
        val q = MusePresets(MuseStore(presets = listOf(synced("ios", "AA:BB:CC:DD:EE:FF-tacl"), synced("android", "AirPods Pro"))))
        assertEquals("android", q.presetFor(profile, out).dspPresetId)
    }

    @Test fun aPresetSyncedAfterTheOutputAppearedReplacesTheVirtualOne() {
        val p = MusePresets()
        val out = ArcOutputs.androidRoute(8, "AirPods Pro", "AA:BB:CC:DD:EE:FF", null, false, false)
        val virtual = p.presetFor(profile, out)
        assertTrue(virtual.isVirtual)
        val reply = JsonObject(mapOf("token" to JsonPrimitive("t1"), "dspPreset" to JsonObject(mapOf(
            "updated" to JsonArray(listOf(JsonObject(mapOf("dspPresetId" to JsonPrimitive("ios"),
                "data" to MuseJson.encodeToJsonElement(DspPreset.serializer(), synced("ios", "AA:BB:CC:DD:EE:FF-tacl")))))),
            "removed" to JsonArray(emptyList())))))
        p.applyReply(reply, emptyList())
        assertEquals("ios", p.presetFor(profile, out).dspPresetId)
        // A preset the user picked herself stays picked.
        p.select(profile, out, virtual.dspPresetId)
        p.update(virtual.dspPresetId) { it }   // edited: saved, no longer virtual
        assertEquals(virtual.dspPresetId, p.presetFor(profile, out).dspPresetId)
    }

    @Test fun oldLoomIdsMoveToArcIds() {
        val dev = DeviceSettings(maxPcmRate = 96000)
        val p = MusePresets(MuseStore(presets = listOf(synced("mine", "usb:1209:10ad")), byOutput = mapOf("$profile|usb:1209:10ad" to "mine"),
            devices = mapOf("usb:1209:10ad" to dev)))
        val out = ArcOutputs.usbDriver(0x1209, 0x10ad, "Loom Test DAC")
        assertEquals("mine", p.presetFor(profile, out).dspPresetId)
        assertEquals(dev, p.store.devices["4617:4269"])
        assertNull(p.store.devices["usb:1209:10ad"])
        assertEquals("4617:4269", p.preset("mine")!!.createdForDeviceId)
        assertFalse(p.store.byOutput.keys.any { it.endsWith("usb:1209:10ad") })
        // The saved preset goes out to the cloud with its new id.
        assertTrue(p.store.pending.any { (it["dspPresetId"] as? JsonPrimitive)?.content == "mine" })
    }
}
