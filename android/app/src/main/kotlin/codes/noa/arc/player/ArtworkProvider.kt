package codes.noa.arc.player

import android.content.ContentProvider
import android.content.ContentValues
import android.net.Uri
import android.os.ParcelFileDescriptor
import android.util.Base64
import codes.noa.arc.ArcApp
import okhttp3.Request

/**
 * Artwork for Android Auto (21.3): the car host loads browse artwork itself and can't reach the Core (pinned
 * self-signed TLS, maybe only on the home network). So item artwork is `content://codes.noa.arc.artwork/<url>`, and
 * this provider streams the image through the app's own Core client. Nothing is cached here; the host caches.
 */
class ArtworkProvider : ContentProvider() {
    companion object {
        const val AUTHORITY = "codes.noa.arc.artwork"
        fun uriFor(url: String): Uri = Uri.parse("content://$AUTHORITY/" + Base64.encodeToString(url.toByteArray(), Base64.URL_SAFE or Base64.NO_WRAP or Base64.NO_PADDING))
        fun urlOf(uri: Uri): String? = uri.lastPathSegment?.let { runCatching { String(Base64.decode(it, Base64.URL_SAFE or Base64.NO_WRAP or Base64.NO_PADDING)) }.getOrNull() }
    }

    override fun onCreate() = true
    override fun getType(uri: Uri) = "image/jpeg"

    override fun openFile(uri: Uri, mode: String): ParcelFileDescriptor? {
        val url = urlOf(uri) ?: return null
        val app = context?.applicationContext as? ArcApp ?: return null
        // Only the Core's own images: exported for the car host, so nothing else may be fetched through it.
        val repo = app.graph.repo
        if (listOfNotNull(repo.endpoint, repo.imageEndpoint).none { ep -> url.startsWith(ep.trimEnd('/') + "/image/") }) return null
        val (read, write) = ParcelFileDescriptor.createPipe()
        Thread {
            ParcelFileDescriptor.AutoCloseOutputStream(write).use { out ->
                runCatching { app.graph.routing.newCall(Request.Builder().url(url).build()).execute().use { r -> if (r.isSuccessful) r.body.byteStream().copyTo(out) } }
            }
        }.apply { name = "arc-artwork"; start() }
        return read
    }

    override fun query(uri: Uri, projection: Array<out String>?, selection: String?, selectionArgs: Array<out String>?, sortOrder: String?) = null
    override fun insert(uri: Uri, values: ContentValues?) = null
    override fun delete(uri: Uri, selection: String?, selectionArgs: Array<out String>?) = 0
    override fun update(uri: Uri, values: ContentValues?, selection: String?, selectionArgs: Array<out String>?) = 0
}
