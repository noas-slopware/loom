package codes.noa.arc.proto

import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.buildJsonObject
import kotlinx.serialization.json.put
import kotlinx.serialization.json.putJsonArray

/**
 * ARC's BROWSING settings as the Core reads them (`browseSettings`, doc 5.1). Defaults are the app's own
 * (`BrowseSettings` in core/preferences_manager.dart): artists by first name, composers by last name, compilations by
 * album title, hidden items off, all four editorial sources on.
 */
data class BrowseSettings(
    /** `originalReleaseDate` or `releaseDate`. */
    val orderAlbumsByDate: String = ORIGINAL_RELEASE_DATE,
    val orderArtistsByLastFirstName: Boolean = false,
    val orderComposersByLastFirstName: Boolean = true,
    val orderVariousArtistsAlbumsByAlbumTitle: Boolean = true,
    val includeHiddenItems: Boolean = false,
    /** Languages the user reads, most comfortable first (`localizationLanguages`). */
    val languages: List<String> = listOf("en"),
    /** Enabled editorial sources in priority order (`localizationContentSources`): `<source>:<language>` pairs ("wikipedia:de"). */
    val contentSources: List<String> = EDITORIAL_SOURCES,
    val uiLanguage: String = "en",
) {
    fun toJson(): JsonObject = buildJsonObject {
        put("orderAlbumsByDate", orderAlbumsByDate)
        put("orderArtistsByLastFirstName", orderArtistsByLastFirstName)
        put("orderComposersByLastFirstName", orderComposersByLastFirstName)
        put("orderVariousArtistsAlbumsByAlbumTitle", orderVariousArtistsAlbumsByAlbumTitle)
        put("includeHiddenItems", includeHiddenItems)
        putJsonArray("localizationLanguages") { languages.ifEmpty { listOf(uiLanguage) }.forEach { add(JsonPrimitive(it)) } }
        // Every entry must contain ':' or the Core answers 500 (doc 5.1); a bare source is the English one.
        putJsonArray("localizationContentSources") { contentSources.forEach { add(JsonPrimitive(if (':' in it) it else "$it:en")) } }
        put("uiLanguage", uiLanguage)
    }

    companion object {
        const val ORIGINAL_RELEASE_DATE = "originalReleaseDate"
        const val RELEASE_DATE = "releaseDate"
        /** On by default, in the order the app sends them [cap] L7. */
        val EDITORIAL_SOURCES = listOf("rovi-albums:en", "wikipedia:en", "rovi-artists:en", "rovi-compositions:en")
        /** Every editorial source ARC offers, with its name ([app] the pool's 24-entry map), in ARC's order. */
        val ALL_EDITORIAL_SOURCES = listOf(
            "rovi-albums:en" to "TiVo album reviews", "wikipedia:en" to "English Wikipedia", "rovi-artists:en" to "TiVo artist biographies",
            "rovi-compositions:en" to "TiVo composition synopses", "wikipedia:de" to "Deutschsprachige Wikipedia", "wikipedia:fr" to "Wikipédia en français",
            "wikipedia:nl" to "Nederlandstalige Wikipedia", "wikipedia:pl" to "Polskojęzyczna Wikipedia", "wikipedia:sv" to "Svenskspråkiga Wikipedia",
            "wikipedia:no" to "Norsk Wikipedia", "wikipedia:da" to "Dansk Wikipedia", "wikipedia:ru" to "Русская Википедия", "wikipedia:it" to "Wikipedia in italiano",
            "wikipedia:hu" to "Magyar Wikipédia", "wikipedia:zh-hans" to "中文维基百科", "wikipedia:zh-hant" to "中文維基百科", "wikipedia:ja" to "ウィキペディア日本語版",
            "wikipedia:ko" to "한국어 위키백과", "wikipedia:es" to "Wikipedia en español", "wikipedia:vi" to "Wikipedia tiếng Việt", "wikipedia:th" to "วิกิพีเดียภาษาไทย",
            "wikipedia:pt" to "Wikipédia em português", "wikipedia:uk" to "Українська Вікіпедія", "wikipedia:en-simple" to "Simple English Wikipedia",
        )
        /** Language names as ARC writes them over the sources and in the name-language list ([app] the pool's 31-entry map). */
        val LANGUAGE_NAMES = linkedMapOf("en" to "English", "en-simple" to "Simple English", "de" to "Deutsch", "fr" to "Français", "nl" to "Nederlands",
            "pl" to "Polski", "sv" to "Svenska", "no" to "Norsk", "da" to "Dansk", "ru" to "Русский", "it" to "Italiano", "hu" to "Magyar", "ja" to "日本語",
            "ko" to "한국어", "es" to "Español", "vi" to "Tiếng Việt", "th" to "ภาษาไทย", "pt" to "Português", "pt-br" to "Português Brasileiro", "uk" to "Українська",
            "zh-hans" to "汉语", "zh-hant" to "漢語", "ar" to "العربية", "ar-eg" to "العربية (مصر)", "bg" to "Български", "cs" to "Čeština", "el" to "Ελληνικά",
            "fi" to "Suomi", "he" to "עברית", "ro" to "Română", "tr" to "Türkçe")
        /** The app LANGUAGE list (set_lang), with the tags ARC sends as `uiLanguage`. */
        val UI_LANGUAGES = listOf("en" to "English", "de" to "Deutsch", "fr" to "Français", "nl" to "Nederlands", "pl" to "Polski", "sv" to "Svenska",
            "no" to "Norsk", "ru" to "Русский", "it" to "Italiano", "hu" to "Magyar", "zh-hans" to "简体中文", "ja" to "日本語", "ko" to "한국어",
            "es" to "Español", "zh-hant" to "繁體中文", "pt-br" to "Português Brasileiro")
    }
}
