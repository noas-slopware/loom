package codes.noa.arc.proto

import kotlinx.serialization.encodeToString
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertThrows
import org.junit.Test

class CryptoTest {
    @Test fun sealOpenRoundTrip() {
        val kp = Sodium.keypair()
        val m = """{"coreId":"x","ü":"한국어"}""".toByteArray()
        val c = Sodium.seal(m, kp.publicKey)
        assertEquals(m.size + 48, c.size)
        assertArrayEquals(m, Sodium.sealOpen(c, kp.publicKey, kp.secretKey))
        val other = Sodium.keypair()
        assertThrows(SodiumException::class.java) { Sodium.sealOpen(c, other.publicKey, other.secretKey) }
    }

    @Test fun keypairFieldsOpenInEitherOrder() {
        // Mirrors the mock: constants A = server pk, B = client sk; fields are box(m, pk=client pk, sk=server sk).
        val srv = Sodium.keypair(); val cli = Sodium.keypair()
        val tx = Sodium.keypair(); val rx = Sodium.keypair()
        fun f(k: ByteArray) = Sodium.box(k, cli.publicKey, srv.secretKey).toHex()
        val resp = KeypairResponse("kp-1", KeyField(publicKey = f(tx.publicKey)), KeyField(publicKey = f(rx.publicKey), privateKey = f(rx.secretKey), validTo = "2099-01-01T00:00:00.000Z"))
        for ((a, b) in listOf(srv.publicKey to cli.secretKey, cli.secretKey to srv.publicKey)) {
            val c = AppConstants("0".repeat(32), "0".repeat(64), a.toHex(), b.toHex(), "0".repeat(64))
            val kp = CloudClient.openKeypair(resp, "core", c)
            assertEquals(tx.publicKey.toHex(), kp.transmitPk)
            assertEquals(rx.secretKey.toHex(), kp.receiveSk)
        }
    }

    @Test fun constantsParse() {
        val c = AppConstants("ab".repeat(16), "01".repeat(32), "02".repeat(32), "03".repeat(32), "04".repeat(32))
        assertEquals(c, AppConstants.parse(ArcJson.encodeToString(c)))
        assertThrows(IllegalArgumentException::class.java) { AppConstants.parse("""{"keyId":"x","signKey":"","serverKeypairA":"","serverKeypairB":"","entitlementKey":""}""") }
    }
}
