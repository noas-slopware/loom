package codes.noa.arc.ui.screens

import androidx.compose.material3.LinearWavyProgressIndicator
import androidx.compose.material3.OutlinedButton
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.rounded.ArrowBack
import androidx.compose.material.icons.rounded.Key
import androidx.compose.material.icons.rounded.Refresh
import androidx.compose.material3.Button
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.ExperimentalMaterial3ExpressiveApi
import androidx.compose.material3.FilledTonalButton
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.LoadingIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import codes.noa.arc.data.ConnState
import codes.noa.arc.data.Phase
import codes.noa.arc.proto.Profile
import codes.noa.arc.ui.components.Portrait

data class OnboardingActions(
    /** Fallback when the ARC download fails: an app constants JSON the user picks. */
    val importConstants: () -> Unit = {},
    /** Read the app constants from Roon's public ARC download (doc 14); runs by itself on the first screen. */
    val fetchConstants: () -> Unit = {},
    val cancelDownload: () -> Unit = {},
    val continueWelcome: () -> Unit = {},
    val login: () -> Unit = {},
    val connect: (String) -> Unit = {},
    val refreshCores: () -> Unit = {},
    val pickProfile: (Profile) -> Unit = {},
    val signOut: () -> Unit = {},
)

@OptIn(ExperimentalMaterial3ExpressiveApi::class)
@Composable
fun OnboardingScreen(conn: ConnState, a: OnboardingActions) {
    val c = MaterialTheme.colorScheme
    Box(Modifier.fillMaxSize().background(Brush.verticalGradient(listOf(c.primaryContainer.copy(alpha = 0.55f), c.surface, c.surface)))) {
        Column(Modifier.align(Alignment.Center).widthIn(max = 560.dp).fillMaxSize().padding(28.dp), verticalArrangement = Arrangement.Center) {
            when (conn.phase) {
                Phase.NeedsConstants -> {
                    // Automatic: start the download on arrival; after a failure or cancel, wait for the user.
                    LaunchedEffect(Unit) { if (!conn.downloadFailed && conn.download == null && !conn.busy) a.fetchConstants() }
                    Icon(Icons.Rounded.Key, null, Modifier.size(56.dp), tint = c.primary)
                    Spacer(Modifier.height(16.dp))
                    Text("Setting up", style = MaterialTheme.typography.displaySmall, fontWeight = FontWeight.SemiBold)
                    Spacer(Modifier.height(12.dp))
                    Text("This app reads the keys it needs from Roon's own ARC download. That is about 31 MB, once; the keys are stored encrypted on this device.",
                        style = MaterialTheme.typography.bodyLarge, color = c.onSurfaceVariant)
                    Spacer(Modifier.height(32.dp))
                    if (!conn.downloadFailed) {
                        val (done, total) = conn.download ?: (0L to 0L)
                        if (total > 0) LinearWavyProgressIndicator(progress = { done.toFloat() / total }, Modifier.fillMaxWidth())
                        else LinearWavyProgressIndicator(Modifier.fillMaxWidth())
                        Spacer(Modifier.height(12.dp))
                        Row(verticalAlignment = Alignment.CenterVertically) {
                            Text(if (total > 0) "%.1f of %.1f MB".format(done / 1048576.0, total / 1048576.0) else "Looking up the ARC download...",
                                Modifier.weight(1f), style = MaterialTheme.typography.bodyMedium, color = c.onSurfaceVariant)
                            TextButton(onClick = a.cancelDownload) { Text("Cancel") }
                        }
                    } else {
                        Button(onClick = a.fetchConstants, Modifier.fillMaxWidth().height(56.dp)) { Text("Try again", style = MaterialTheme.typography.titleMedium) }
                        Spacer(Modifier.height(24.dp))
                        Text("Or pick an app constants file (JSON) you made yourself.", style = MaterialTheme.typography.bodyMedium, color = c.onSurfaceVariant)
                        Spacer(Modifier.height(8.dp))
                        OutlinedButton(onClick = a.importConstants, Modifier.fillMaxWidth().height(56.dp)) { Text("Choose file", style = MaterialTheme.typography.titleMedium) }
                    }
                }
                Phase.Welcome -> {
                    Spacer(Modifier.weight(1f))
                    Text("All your music, everywhere you go.", style = MaterialTheme.typography.displayMedium, fontWeight = FontWeight.SemiBold)
                    Spacer(Modifier.weight(1f))
                    Button(onClick = a.continueWelcome, Modifier.fillMaxWidth().height(56.dp)) { Text("Continue", style = MaterialTheme.typography.titleMedium) }
                    Spacer(Modifier.height(16.dp))
                    Text("By continuing, you agree to the Terms and Conditions and the Privacy policy", style = MaterialTheme.typography.bodySmall,
                        color = c.onSurfaceVariant, textAlign = TextAlign.Center, modifier = Modifier.fillMaxWidth())
                    Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.Center) {
                        TextButton(onClick = {}) { Text("Language") }; TextButton(onClick = {}) { Text("Need help?") }
                    }
                }
                Phase.Login -> {
                    Spacer(Modifier.weight(1f))
                    Text("Login to your Roon account", style = MaterialTheme.typography.displaySmall, fontWeight = FontWeight.SemiBold)
                    Spacer(Modifier.weight(1f))
                    if (conn.busy) LoadingIndicator(Modifier.align(Alignment.CenterHorizontally).size(64.dp))
                    else Button(onClick = a.login, Modifier.fillMaxWidth().height(56.dp)) { Text("Login", style = MaterialTheme.typography.titleMedium) }
                }
                Phase.PickCore, Phase.Connecting -> {
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        IconButton(onClick = a.signOut) { Icon(Icons.AutoMirrored.Rounded.ArrowBack, "Sign out") }
                        Column(Modifier.weight(1f)) {
                            Text("Signed in", style = MaterialTheme.typography.titleMedium)
                            conn.email?.let { Text(it, style = MaterialTheme.typography.bodyMedium, color = c.onSurfaceVariant) }
                        }
                        IconButton(onClick = a.refreshCores) { Icon(Icons.Rounded.Refresh, "Refresh") }
                    }
                    Spacer(Modifier.height(24.dp))
                    if (conn.cores.isEmpty()) Text(if (conn.busy) "Looking for your Roon Server..." else "No Roon Server found for this account.", style = MaterialTheme.typography.bodyLarge)
                    conn.cores.forEach { core ->
                        val ready = core.clientData?.loadStatus == "ready"
                        Card(Modifier.fillMaxWidth().padding(vertical = 8.dp), shape = MaterialTheme.shapes.extraLarge,
                            colors = CardDefaults.cardColors(containerColor = c.surfaceContainerHigh)) {
                            Column(Modifier.padding(20.dp)) {
                                Text(core.name ?: core.coreId, style = MaterialTheme.typography.headlineSmall)
                                Row(verticalAlignment = Alignment.CenterVertically) {
                                    Box(Modifier.size(10.dp).clip(CircleShape).background(if (ready) c.primary else c.error))
                                    Spacer(Modifier.width(8.dp))
                                    Text(if (ready) "Online and ready" else (core.clientData?.loadStatus ?: "Unknown"), style = MaterialTheme.typography.bodyMedium)
                                }
                                core.displayVersion?.let { Text(it, style = MaterialTheme.typography.bodySmall, color = c.onSurfaceVariant) }
                                Spacer(Modifier.height(16.dp))
                                if (conn.busy) LoadingIndicator(Modifier.size(48.dp))
                                else FilledTonalButton(onClick = { a.connect(core.coreId) }) { Text("Connect") }
                            }
                        }
                    }
                }
                Phase.PickProfile -> {
                    Text("Who's listening today?", style = MaterialTheme.typography.displaySmall, fontWeight = FontWeight.SemiBold)
                    Spacer(Modifier.height(32.dp))
                    Row(horizontalArrangement = Arrangement.spacedBy(24.dp)) {
                        conn.profiles.forEach { p ->
                            Column(Modifier.width(112.dp).clickable { a.pickProfile(p) }, horizontalAlignment = Alignment.CenterHorizontally) {
                                Portrait(p.imageUrl, Modifier.fillMaxWidth())
                                Spacer(Modifier.height(8.dp))
                                Text(p.name ?: "", style = MaterialTheme.typography.titleMedium)
                            }
                        }
                    }
                }
                Phase.Ready -> {}
            }
            conn.error?.let { Spacer(Modifier.height(16.dp)); Text(it, color = c.error, style = MaterialTheme.typography.bodyMedium) }
        }
    }
}
