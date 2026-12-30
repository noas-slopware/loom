import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// Settings > Library > Import settings (component_import_settings). Roon's groups and wording; a change goes into a
// change set (the checkmark next to a changed group puts the group back) and the set is sent as one importSettingsSet
// {changes} when the page is left, as Roon applies it on leave. Members are the Core's LibrarySettingsInfo; the string
// ones take "metadata" / "local" / "best" (artwork), "metadata" / "local" / "merge" (credits) and
// "file_creation_time" / "file_modification_time" / "roon_import_time".
FormCard.FormCardPage {
    id: page
    title: "Import settings"
    property var navArgs: ({})
    property var changes: ({})
    property bool shown: false
    readonly property var imp: Roon.libraryMaintenance.import || ({})

    readonly property var boolPair: [{ value: false, text: "Prefer Roon metadata" }, { value: true, text: "Prefer file" }]
    readonly property var bestChoices: [{ value: "metadata", text: "Prefer Roon metadata" }, { value: "local", text: "Prefer file" }, { value: "best", text: "Prefer best" }]
    readonly property var creditChoices: [{ value: "metadata", text: "Prefer Roon metadata" }, { value: "local", text: "Prefer file" }, { value: "merge", text: "Merge Roon and file" }]
    readonly property var dateChoices: [{ value: "file_creation_time", text: "File creation time" }, { value: "file_modification_time", text: "File modification time" }, { value: "roon_import_time", text: "Roon import timestamp" }]
    readonly property var showPair: [{ value: true, text: "Display" }, { value: false, text: "Hide" }]
    // A Core without it sends no value.
    readonly property bool discDisplay: typeof imp.DisplayDiscMetadata === "boolean"
    function choicesFor(kind) { return kind === "bool" ? boolPair : kind === "show" ? showPair : kind === "best" ? bestChoices : kind === "credit" ? creditChoices : dateChoices; }

    readonly property var groups: [
        { title: "Genre settings", text: "These settings determine which genres will be displayed within Roon.", rows: [
            { k: "UseMetadataGenres", kind: "switch", label: "Use genres from Roon's metadata database" },
            { k: "UseLocalGenres", kind: "switch", label: "Use genres extracted from file tags" }] },
        { title: "Metadata preferences for albums", rows: [
            { k: "AlbumPreferLocalMainImage", kind: "best", label: "Artwork" },
            { k: "AlbumPreferLocalTitle", kind: "bool", label: "Title" },
            { k: "AlbumPreferLocalPerformedBy", kind: "bool", label: "Album artist" },
            { k: "AlbumPreferLocalPerformanceGrouping", kind: "bool", label: "Composition/part grouping" },
            { k: "AlbumPreferLocalOriginalReleaseDate", kind: "bool", label: "Original release date" },
            { k: "AlbumPreferLocalReleaseDate", kind: "bool", label: "Release date" },
            { k: "AlbumPreferLocalLabels", kind: "bool", label: "Labels" },
            { k: "AlbumPreferLocalCountry", kind: "bool", label: "Country" },
            { k: "AlbumPreferLocalProductCode", kind: "bool", label: "Product code" },
            { k: "AlbumPreferLocalCatalogNumber", kind: "bool", label: "Catalog number" }] },
        { title: "Metadata preferences for discs", rows: (discDisplay ? [{ k: "DisplayDiscMetadata", kind: "show", label: "Display disc metadata" }] : []).concat([
            { k: "DiscPreferLocalImage", kind: "best", label: "Disc artwork" },
            { k: "DiscPreferLocalTitle", kind: "bool", label: "Disc title" },
            { k: "DiscPreferLocalReleaseDate", kind: "bool", label: "Disc year" }]) },
        { title: "Metadata preferences for tracks", rows: [
            { k: "TrackPreferLocalTitle", kind: "bool", label: "Track's title" },
            { k: "TrackPreferLocalLyrics", kind: "bool", label: "Lyrics" },
            { k: "TrackPreferLocalLRC", kind: "bool", label: "Timecode lyrics" },
            { k: "TrackPreferLocalTrackNumber", kind: "bool", label: "Track's Track number" },
            { k: "TrackPreferLocalMediaNumber", kind: "bool", label: "Track's Media number" },
            { k: "TrackPreferLocalPerformanceLocation", kind: "bool", label: "Track's Recording location" },
            { k: "TrackPreferLocalPerformanceStartDate", kind: "bool", label: "Track's Recording start date" },
            { k: "TrackPreferLocalPerformanceEndDate", kind: "bool", label: "Track's Recording end date" },
            { k: "TrackPreferLocalMainPerformerCredits", kind: "credit", label: "Track's main performer credits" },
            { k: "TrackPreferLocalPerformerCredits", kind: "credit", label: "Track's other performer credits" },
            { k: "TrackPreferLocalComposerCredits", kind: "credit", label: "Track's composer credits" },
            { k: "TrackPreferLocalConductorCredits", kind: "credit", label: "Track's conductor credits" },
            { k: "TrackPreferLocalEnsembleCredits", kind: "credit", label: "Track's ensemble credits" },
            { k: "TrackPreferLocalProductionCredits", kind: "credit", label: "Track's production credits" }] },
        { title: "Track import dates", text: "Applies only to local media.", rows: [
            { k: "TrackImportDateBehavior", kind: "date", label: "Import date defaults to" },
            { k: "TrackImportDateUseImportDateTag", kind: "switch", label: "Use IMPORTDATE tag when present" }] },
        { title: "ReplayGain tags", text: "Roon performs Volume leveling with a target loudness of -14 LUFS, per the EBU R128 specification. When importing ReplayGain values, Roon will adjust gain values based on REPLAYGAIN_REFERENCE_LOUDNESS or, if that is not present, an assumed reference loudness of -18 LUFS.", rows: [
            { k: "TrackUseReplayGainTags", kind: "switch", label: "Use REPLAYGAIN_* tags when present" },
            { k: "TrackPreferReplayGainTags", kind: "switch", label: "REPLAYGAIN_* tags override Roon's audio analysis" }] },
        { title: "Album version settings", text: "Album version information is used to represent distinguishing information about the album like \"Remastered\" or \"SACD\". These settings determine how Roon populates this information automatically.", rows: [
            { k: "AlbumVersionSupportsParens", kind: "switch", label: "Look for Album version in parentheses" },
            { k: "AlbumVersionSupportsBrackets", kind: "switch", label: "Look for Album version in square brackets" },
            { k: "AlbumVersionSupportsBraces", kind: "switch", label: "Look for Album version in curly braces" },
            { k: "AlbumVersionSupportsAngles", kind: "switch", label: "Look for Album version in angle brackets" },
            { k: "AlbumVersionExtractFromAlbumTitleTag", kind: "switch", label: "Extract Album version from album title" },
            { k: "AlbumVersionExtractFromPaths", kind: "switch", label: "Extract Album version from file path" },
            { k: "AlbumVersionExtractFromVersionTag", kind: "switch", label: "Extract Album version from VERSION tag" }] },
        { title: "File tag delimiters", text: "These delimiters are used to split file tags that contain Multiple values. To use multiple delimiters, separate them with spaces.", rows: [
            { k: "GenreTagDelimiters", kind: "text", label: "Tag delimiters for genre tags" },
            { k: "ArtistTagDelimiters", kind: "text", label: "Tag delimiters for artist/composer/label tags" }] }
    ]

    function val(k) { return changes.hasOwnProperty(k) ? changes[k] : imp[k]; }
    function setVal(k, v) {
        const c = Object.assign({}, changes);
        if (v === imp[k]) delete c[k]; else c[k] = v;
        changes = c;
    }
    function dirty(g) { return g.rows.some(r => changes.hasOwnProperty(r.k)); }
    function resetGroup(g) {
        const c = Object.assign({}, changes);
        g.rows.forEach(r => { delete c[r.k]; });
        changes = c;
    }
    // Leaving the page applies the change set, once.
    function apply() {
        if (Object.keys(changes).length === 0)
            return;
        Roon.muse("importSettingsSet", { changes: changes });
        changes = {};
    }
    function reload() { Roon.muse("importSettingsLoad"); }
    // Screenshot hook: change one switch and one radio so the group markers show.
    function shotChange() { setVal("UseMetadataGenres", false); setVal("AlbumPreferLocalTitle", true); }

    onIsCurrentPageChanged: {
        if (isCurrentPage) shown = true;
        else if (shown) apply();
    }
    Component.onCompleted: reload()
    Component.onDestruction: apply()

    FormCard.FormSectionText {
        Layout.topMargin: Kirigami.Units.largeSpacing
        // Outside a card: on the section headers' edge (FormHeader sits a smallSpacing inside a width-restricted card), not
        // on the card's border, so the intro and the section headers share one left edge.
        Layout.maximumWidth: Kirigami.Units.gridUnit * 30 - 2 * Kirigami.Units.smallSpacing
        text: "Import settings enable you to exercise control over how Roon interprets your music files. After making changes to Import settings, Roon will re-evaluate the data from your files and then apply the updates your library. Depending on the size of your library and the performance of your Roon Server, this process may take some time."
    }

    Component {
        id: switchRow
        FormCard.FormSwitchDelegate {
            property var row
            text: row ? row.label : ""
            Binding on checked { value: !!(row && page.val(row.k)) }
            onToggled: page.setVal(row.k, checked)
        }
    }
    Component {
        id: radioRow
        ImportPreferRow {
            property var row
            label: row ? row.label : ""
            choices: row ? page.choicesFor(row.kind) : []
            current: row ? page.val(row.k) : undefined
            onChosen: value => page.setVal(row.k, value)
        }
    }
    Component {
        id: textRow
        FormCard.FormTextFieldDelegate {
            id: tf
            property var row
            label: row ? row.label : ""
            Binding { target: tf; property: "text"; value: row ? String(page.val(row.k) || "") : ""; when: !tf.fieldActiveFocus }
            onEditingFinished: if (row && text !== String(page.val(row.k) || "")) page.setVal(row.k, text)
        }
    }

    Repeater {
        model: page.groups
        delegate: ColumnLayout {
            id: grp
            required property var modelData
            Layout.fillWidth: true
            spacing: 0
            FormCard.FormHeader {
                title: grp.modelData.title
                trailing: Controls.ToolButton {
                    visible: page.dirty(grp.modelData)
                    icon.name: "dialog-ok-apply"
                    text: "Undo the changes in this group."
                    display: Controls.AbstractButton.IconOnly
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: text
                    onClicked: page.resetGroup(grp.modelData)
                }
            }
            FormCard.FormCard {
                FormCard.FormSectionText { visible: !!grp.modelData.text; text: grp.modelData.text || "" }
                Repeater {
                    model: grp.modelData.rows
                    delegate: ColumnLayout {
                        id: rowWrap
                        required property var modelData
                        required property int index
                        Layout.fillWidth: true
                        spacing: 0
                        FormCard.FormDelegateSeparator { visible: rowWrap.index > 0 || !!grp.modelData.text }
                        Loader {
                            Layout.fillWidth: true
                            sourceComponent: rowWrap.modelData.kind === "switch" ? switchRow : rowWrap.modelData.kind === "text" ? textRow : radioRow
                            onLoaded: item.row = rowWrap.modelData
                        }
                    }
                }
            }
        }
    }
}
