package codes.noa.arc

import android.content.Intent
import android.net.Uri
import android.os.Bundle
import android.widget.Toast
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.contract.ActivityResultContracts
import androidx.browser.customtabs.CustomTabsIntent
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.getValue
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import androidx.lifecycle.lifecycleScope
import codes.noa.arc.proto.ArcJson
import codes.noa.arc.proto.CoreClient
import codes.noa.arc.proto.NetConfig
import codes.noa.arc.ui.ArcApp
import codes.noa.arc.ui.components.LocalImageResolver
import codes.noa.arc.ui.screens.OnboardingActions
import codes.noa.arc.ui.theme.ArcTheme
import kotlinx.coroutines.launch

class MainActivity : ComponentActivity() {
    private val graph get() = (application as ArcApp).graph

    /** Storage Access Framework picker for the app constants JSON. */
    private val pickConstants = registerForActivityResult(ActivityResultContracts.OpenDocument()) { uri: Uri? ->
        uri ?: return@registerForActivityResult
        val text = runCatching { contentResolver.openInputStream(uri)!!.use { it.readBytes().decodeToString() } }.getOrNull()
        val r = text?.let { graph.repo.importConstants(it) }
        Toast.makeText(this, if (r?.isSuccess == true) "App constants imported" else "That file is not an app constants JSON", Toast.LENGTH_LONG).show()
    }

    /**
     * BLUETOOTH_CONNECT, asked once a Bluetooth device is the output (ARC asks for it the same way): without it Android
     * hides the device's address and alias, and presets made for it on an iPhone (`<MAC>-tacl`) cannot match.
     */
    private val askBluetooth = registerForActivityResult(ActivityResultContracts.RequestPermission()) { granted -> if (granted) graph.muse.outputsChanged() }
    private var askedBluetooth = false
    /**
     * Notifications, asked once at start (Android 13+). Stock Android shows the media player without it,
     * but One UI hides the notifications of an app that never asked, the player on the lock screen included.
     */
    private val askNotifications = registerForActivityResult(ActivityResultContracts.RequestPermission()) { }

    override fun onCreate(savedInstanceState: Bundle?) {
        // Trace sections (arc.*) and reportFullyDrawn (ArcApp, first frame) split a cold start in a Perfetto / `am start -W` run.
        android.os.Trace.beginSection("arc.activity.onCreate")
        enableEdgeToEdge()
        super.onCreate(savedInstanceState)
        if (savedInstanceState == null) { applyDebugExtras(intent); handleLogin(intent); handleUsb(intent) }
        val onboarding = OnboardingActions(
            importConstants = { pickConstants.launch(arrayOf("application/json", "text/plain", "*/*")) },
            fetchConstants = { lifecycleScope.launch { graph.repo.fetchConstants() } },
            cancelDownload = { graph.repo.cancelConstantsDownload() },
            continueWelcome = { graph.repo.continueFromWelcome() },
            login = { CustomTabsIntent.Builder().build().launchUrl(this, Uri.parse(graph.repo.loginUrl())) },
            connect = { id -> lifecycleScope.launch { graph.repo.connectCore(id) } },
            refreshCores = { lifecycleScope.launch { graph.repo.refreshCores() } },
            pickProfile = { p -> lifecycleScope.launch { graph.repo.pickProfile(p) } },
            signOut = { graph.repo.disconnect() },
        )
        if (savedInstanceState == null && android.os.Build.VERSION.SDK_INT >= 33 &&
            checkSelfPermission(android.Manifest.permission.POST_NOTIFICATIONS) != android.content.pm.PackageManager.PERMISSION_GRANTED)
            askNotifications.launch(android.Manifest.permission.POST_NOTIFICATIONS)
        // MUSE is built by AppGraph.warm off the main thread; waiting for it here held onCreate (and the first frame).
        if (android.os.Build.VERSION.SDK_INT >= 31) lifecycleScope.launch {
            kotlinx.coroutines.withContext(kotlinx.coroutines.Dispatchers.Default) { graph.muse }.ui.collect { u ->
                if (u.output.type == "bluetooth" && !askedBluetooth &&
                    checkSelfPermission(android.Manifest.permission.BLUETOOTH_CONNECT) != android.content.pm.PackageManager.PERMISSION_GRANTED) {
                    askedBluetooth = true
                    askBluetooth.launch(android.Manifest.permission.BLUETOOTH_CONNECT)
                }
            }
        }
        setContent {
            // The stored settings from the first frame (read by AppGraph.warm): defaults first flashed the theme and
            // reloaded every page whose key holds a setting.
            val s by graph.settings.flow.collectAsStateWithLifecycle(initialValue = graph.currentSettingsValue())
            ArcTheme(s.theme) {
                // Offline, downloaded covers come from the files kept with the downloads (16.4).
                CompositionLocalProvider(LocalImageResolver provides { uri, size, aspect ->
                    if (s.offlineMode) graph.downloads.coverFile(uri)?.let { android.net.Uri.fromFile(it).toString() }   // nothing from the network offline
                    else graph.repo.imageEndpoint?.let { CoreClient.expandImage(it, uri, size, aspect) } ?: uri?.takeUnless { it.startsWith("api:") } }) {
                    ArcApp(graph, onboarding)
                }
            }
        }
        android.os.Trace.endSection()
    }

    /** Leaving the screen (home, another app, screen off): the queue position is written as it is now. */
    override fun onStop() {
        super.onStop()
        graph.player.saveNow()
    }

    override fun onNewIntent(intent: Intent) {
        super.onNewIntent(intent)
        handleLogin(intent)
        handleUsb(intent)
    }

    /** Opened for a USB DAC that was just plugged in (the system's grant comes with it): let the driver look. */
    private fun handleUsb(intent: Intent?) {
        if (intent?.action == android.hardware.usb.UsbManager.ACTION_USB_DEVICE_ATTACHED) graph.usb.refresh()
    }

    /** `roonarc://login?code=...` from the SSO Custom Tab. */
    private fun handleLogin(intent: Intent?) {
        val data = intent?.data ?: return
        if (data.scheme != "roonarc") return
        lifecycleScope.launch { graph.repo.handleCallback(data.toString()) }
    }

    /**
     * Debug builds only: `am start -n codes.noa.arc/.MainActivity --es arc.constants '<json>' --es arc.net '<NetConfig json>' --es arc.auth '<json>'`
     * points the app at a mock (bases, pins) without touching release behaviour.
     */
    private fun applyDebugExtras(intent: Intent?) {
        if (!BuildConfig.DEBUG || intent == null) return
        intent.getStringExtra("arc.net")?.let { n -> runCatching { graph.secure.netOverride = ArcJson.decodeFromString(NetConfig.serializer(), n) } }
        intent.getStringExtra("arc.constants")?.let { graph.repo.importConstants(it) }
        // A signed-in Roon account from tools/arc-probe ({userId, accountToken}), so the lab emulator runs on the real Core
        // without typing a password. The app takes a fresh grant with it at once.
        intent.getStringExtra("arc.auth")?.let { a -> graph.repo.importAuth(a) }
    }
}
