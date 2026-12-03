import QtQuick
import Loom

// Roon's component_import_settings, as a dialog: the intro, "Genre settings", "Metadata preferences for albums / discs /
// tracks" (Roon metadata or file per field; artwork adds "Prefer best"; credits add "Merge Roon and file"), "Track import
// dates", "ReplayGain tags", "Album version settings" and "File tag delimiters". The members are the Core's
// LibrarySettingsInfo (libraryMaintenance.import after importSettingsLoad); a change is importSettingsSet {changes}.
// Value names are the Core's strings (LibrarySettings): artwork "metadata" / "local" / "best", credits "metadata" / "local" /
// "merge", import date "roon_import_time" / "file_creation_time" / "file_modification_time".
DDialog {
    id: root
    readonly property var imp: Roon.libraryMaintenance.import || ({})
    heading: "Import settings"
    dialogWidth: 680
    onAboutToShow: Roon.muse("importSettingsLoad")
    function set(k, v) { const c = {}; c[k] = v; Roon.muse("importSettingsSet", { changes: c }); }
    component Section: StyledText { width: parent ? parent.width : 0; topPadding: Ui.spacingM; font.weight: Ui.fontWeightMedium; color: Theme.primary }
    component Note: StyledText { width: parent ? parent.width : 0; color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall; wrapMode: Text.WordWrap; elide: Text.ElideNone }
    component Switch: Item {
        id: sw
        property string key
        property string text
        visible: root.imp[key] !== undefined
        width: parent ? parent.width : 0
        height: visible ? Math.max(44, swText.implicitHeight + Ui.spacingS) : 0
        StyledText { id: swText; anchors.left: parent.left; anchors.right: t.left; anchors.rightMargin: Ui.spacingM; anchors.verticalCenter: parent.verticalCenter; text: sw.text; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        DToggle { id: t; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; checked: !!root.imp[sw.key]; onToggled: on => root.set(sw.key, on) }
    }
    // A "Prefer Roon metadata" / "Prefer file" pair (bool members: true is the file).
    component Pref: Item {
        id: pf
        property string key
        property string text
        visible: root.imp[key] !== undefined
        width: parent ? parent.width : 0
        readonly property bool stacked: width < 420
        height: visible ? (stacked ? pfText.implicitHeight + g.implicitHeight + Ui.spacingS : Math.max(44, pfText.implicitHeight + Ui.spacingS)) : 0
        StyledText {
            id: pfText
            anchors.left: parent.left
            anchors.right: pf.stacked ? parent.right : g.left
            anchors.rightMargin: pf.stacked ? 0 : Ui.spacingM
            anchors.top: pf.stacked ? parent.top : undefined
            anchors.verticalCenter: pf.stacked ? undefined : parent.verticalCenter
            text: pf.text
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
        }
        ConnectedButtonGroup {
            id: g
            anchors.right: pf.stacked ? undefined : parent.right
            anchors.left: pf.stacked ? parent.left : undefined
            anchors.bottom: pf.stacked ? parent.bottom : undefined
            anchors.verticalCenter: pf.stacked ? undefined : parent.verticalCenter
            buttonHeight: Ui.buttonHeightXS
            value: !!root.imp[pf.key]
            options: [{ text: "Prefer Roon metadata", value: false }, { text: "Prefer file", value: true }]
            onSelected: v => root.set(pf.key, v)
        }
    }
    // String members with more choices (artwork, credits, import date).
    component Pick: Item {
        id: pk
        property string key
        property string text
        property var options: []
        visible: root.imp[key] !== undefined
        width: parent ? parent.width : 0
        readonly property bool stacked: width < 420
        height: visible ? (stacked ? pkText.implicitHeight + c.implicitHeight + Ui.spacingS : Math.max(48, pkText.implicitHeight + Ui.spacingS)) : 0
        StyledText {
            id: pkText
            anchors.left: parent.left
            anchors.right: pk.stacked ? parent.right : c.left
            anchors.rightMargin: pk.stacked ? 0 : Ui.spacingM
            anchors.top: pk.stacked ? parent.top : undefined
            anchors.verticalCenter: pk.stacked ? undefined : parent.verticalCenter
            text: pk.text
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
        }
        ChoiceField {
            id: c
            anchors.right: pk.stacked ? undefined : parent.right
            anchors.left: pk.stacked ? parent.left : undefined
            anchors.bottom: pk.stacked ? parent.bottom : undefined
            anchors.verticalCenter: pk.stacked ? undefined : parent.verticalCenter
            fieldWidth: pk.stacked ? pk.width : 230
            options: pk.options
            value: root.imp[pk.key]
            placeholder: String(root.imp[pk.key] || "")
            onChoose: v => root.set(pk.key, v)
        }
    }
    readonly property var creditChoices: [{ value: "metadata", label: "Prefer Roon metadata" }, { value: "local", label: "Prefer file" }, { value: "merge", label: "Merge Roon and file" }]

    Note { text: "Import settings enable you to exercise control over how Roon interprets your music files. After making changes to Import settings, Roon will re-evaluate the data from your files and then apply the updates your library. Depending on the size of your library and the performance of your Roon Server, this process may take some time."; font.pixelSize: Ui.fontSizeMedium }
    Section { text: "Genre settings" }
    Note { text: "These settings determine which genres will be displayed within Loom." }
    Switch { key: "UseMetadataGenres"; text: "Use genres from Roon's metadata database" }
    Switch { key: "UseLocalGenres"; text: "Use genres extracted from file tags" }
    Section { text: "Metadata preferences for albums" }
    Pick { key: "AlbumPreferLocalMainImage"; text: "Artwork"; options: [{ value: "metadata", label: "Prefer Roon metadata" }, { value: "local", label: "Prefer file" }, { value: "best", label: "Prefer best" }] }
    Pref { key: "AlbumPreferLocalTitle"; text: "Title" }
    Pref { key: "AlbumPreferLocalPerformedBy"; text: "Album artist" }
    Pref { key: "AlbumPreferLocalPerformanceGrouping"; text: "Composition/part grouping" }
    Pref { key: "AlbumPreferLocalOriginalReleaseDate"; text: "Original release date" }
    Pref { key: "AlbumPreferLocalReleaseDate"; text: "Release date" }
    Pref { key: "AlbumPreferLocalIsCompilation"; text: "Compilation" }
    Pref { key: "AlbumPreferLocalLabels"; text: "Labels" }
    Pref { key: "AlbumPreferLocalCountry"; text: "Country" }
    Pref { key: "AlbumPreferLocalProductCode"; text: "Product code" }
    Pref { key: "AlbumPreferLocalCatalogNumber"; text: "Catalog number" }
    Section { text: "Metadata preferences for discs" }
    Pick { key: "DiscPreferLocalImage"; text: "Disc artwork"; options: [{ value: "metadata", label: "Prefer Roon metadata" }, { value: "local", label: "Prefer file" }, { value: "best", label: "Prefer best" }] }
    Pref { key: "DiscPreferLocalTitle"; text: "Disc title" }
    Pref { key: "DiscPreferLocalReleaseDate"; text: "Disc year" }
    Section { text: "Metadata preferences for tracks" }
    Pref { key: "TrackPreferLocalTitle"; text: "Track's title" }
    Pref { key: "TrackPreferLocalTrackNumber"; text: "Track's Track number" }
    Pref { key: "TrackPreferLocalMediaNumber"; text: "Track's Media number" }
    Pref { key: "TrackPreferLocalPerformanceLocation"; text: "Track's Recording location" }
    Pref { key: "TrackPreferLocalPerformanceStartDate"; text: "Track's Recording start date" }
    Pref { key: "TrackPreferLocalPerformanceEndDate"; text: "Track's Recording end date" }
    Pref { key: "TrackPreferLocalIsLive"; text: "Live" }
    Pref { key: "TrackPreferLocalLyrics"; text: "Lyrics" }
    Pref { key: "TrackPreferLocalLRC"; text: "Timecode lyrics" }
    Pick { key: "TrackPreferLocalMainPerformerCredits"; text: "Track's main performer credits"; options: root.creditChoices }
    Pick { key: "TrackPreferLocalPerformerCredits"; text: "Track's other performer credits"; options: root.creditChoices }
    Pick { key: "TrackPreferLocalComposerCredits"; text: "Track's composer credits"; options: root.creditChoices }
    Pick { key: "TrackPreferLocalConductorCredits"; text: "Track's conductor credits"; options: root.creditChoices }
    Pick { key: "TrackPreferLocalEnsembleCredits"; text: "Track's ensemble credits"; options: root.creditChoices }
    Pick { key: "TrackPreferLocalProductionCredits"; text: "Track's production credits"; options: root.creditChoices }
    Section { text: "Track import dates" }
    Note { text: "Applies only to local media." }
    Pick { key: "TrackImportDateBehavior"; text: "Import date defaults to"; options: [{ value: "file_creation_time", label: "File creation time" }, { value: "file_modification_time", label: "File modification time" }, { value: "roon_import_time", label: "Roon import timestamp" }] }
    Switch { key: "TrackImportDateUseImportDateTag"; text: "Use IMPORTDATE tag when present" }
    Section { text: "ReplayGain tags" }
    Note { text: "Roon performs Volume leveling with a target loudness of -14 LUFS, per the EBU R128 specification. When importing ReplayGain values, Roon will adjust gain values based on REPLAYGAIN_REFERENCE_LOUDNESS or, if that is not present, an assumed reference loudness of -18 LUFS." }
    Switch { key: "TrackUseReplayGainTags"; text: "Use REPLAYGAIN_* tags when present" }
    Switch { key: "TrackPreferReplayGainTags"; text: "REPLAYGAIN_* tags override Roon's audio analysis" }
    Section { text: "Album version settings" }
    Note { text: "Album version information is used to represent distinguishing information about the album like \"Remastered\" or \"SACD\". These settings determine how Roon populates this information automatically." }
    Switch { key: "AlbumVersionSupportsParens"; text: "Look for Album version in parentheses" }
    Switch { key: "AlbumVersionSupportsBrackets"; text: "Look for Album version in square brackets" }
    Switch { key: "AlbumVersionSupportsBraces"; text: "Look for Album version in curly braces" }
    Switch { key: "AlbumVersionSupportsAngles"; text: "Look for Album version in angle brackets" }
    Switch { key: "AlbumVersionExtractFromAlbumTitleTag"; text: "Extract Album version from album title" }
    Switch { key: "AlbumVersionExtractFromPaths"; text: "Extract Album version from file path" }
    Switch { key: "AlbumVersionExtractFromVersionTag"; text: "Extract Album version from VERSION tag" }
    Section { text: "File tag delimiters" }
    Note { text: "These delimiters are used to split file tags that contain Multiple values. To use multiple delimiters, separate them with spaces." }
    DTextField { visible: root.imp.GenreTagDelimiters !== undefined; width: parent.width; label: "Tag delimiters for genre tags"; text: String(root.imp.GenreTagDelimiters || ""); onAccepted: root.set("GenreTagDelimiters", text) }
    DTextField { visible: root.imp.ArtistTagDelimiters !== undefined; width: parent.width; label: "Tag delimiters for artist/composer/label tags"; text: String(root.imp.ArtistTagDelimiters || ""); onAccepted: root.set("ArtistTagDelimiters", text) }
    buttons: [ DButton { variant: "text"; text: "Done"; onClicked: root.close() } ]
}
