package codes.noa.arc.ui.screens

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.automirrored.rounded.ArrowBack
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.ListItem
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TopAppBar
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp

/** What is built into the app: its name, its licence and the asset with the text (build.gradle.kts, licenseAssets). */
internal class Licensed(val name: String, val license: String, val file: String)

internal val LICENSES = listOf(
    Licensed("Loom ARC", "GPL-3.0-or-later. Source: github.com/noas-slopware/loom", "loom"),
    Licensed("Apple Lossless Audio Codec", "Apache-2.0", "alac"),
    Licensed("libFLAC", "BSD-3-Clause", "flac"),
    Licensed("libusb", "LGPL-2.1-or-later", "libusb"),
    Licensed("The SoX Resampler library", "LGPL-2.1-or-later", "soxr"),
    Licensed("GNU Lesser General Public License 2.1", "For libusb and the SoX Resampler library", "lgpl"),
    Licensed("libsodium", "ISC", "libsodium"),
    Licensed("Lazysodium", "MPL-2.0. Source: github.com/terl/lazysodium-android", "mpl"),
    Licensed("AndroidX, Media3, Kotlin, OkHttp, Coil, JNA", "Apache-2.0", "alac"),
)

/** Settings > Open source licenses: the list, or with [file] one text. */
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun LicensesScreen(file: String?, back: () -> Unit, open: (String) -> Unit) {
    val context = LocalContext.current
    Column(Modifier.fillMaxSize()) {
        TopAppBar(title = { Text(LICENSES.firstOrNull { it.file == file }?.name ?: "Open source licenses") },
            navigationIcon = { IconButton(onClick = back) { Icon(Icons.AutoMirrored.Rounded.ArrowBack, "Back") } })
        if (file == null) LazyColumn(contentPadding = PaddingValues(bottom = 32.dp)) {
            items(LICENSES) { l -> ListItem(headlineContent = { Text(l.name) }, supportingContent = { Text(l.license) }, modifier = Modifier.clickable { open(l.file) }) }
        } else {
            // By paragraph (the GPL as one Text is measured whole on every frame it moves), without the files' 80 column line breaks.
            val parts = remember(file) { context.assets.open("licenses/$file.txt").bufferedReader().use { it.readText() }.split(Regex("\\n\\s*\\n")).map { it.trim().replace(Regex("\\s*\\n\\s*"), " ") }.filter { it.isNotEmpty() } }
            LazyColumn(contentPadding = PaddingValues(start = 20.dp, end = 20.dp, bottom = 32.dp)) {
                items(parts) { Text(it + "\n", style = MaterialTheme.typography.bodySmall) }
            }
        }
    }
}
