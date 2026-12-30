import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's "Metadata preference" tab (Many*Edit): "Set preference for N albums:" and per field two links ("Prefer Roon" / "Prefer file")
// plus a checkmark that clears the choice; albums also "Set preference for the tracks of N albums" and the import date
// ("Prefer file modification date" / "Prefer file creation date" / "Prefer Roon import time").
// `prefs` is {key: "meta" | "file" | "base" | "modification" | "creation" | "roon"}; setPref(key, value) / clearPref(key) tell the host.
// `withDiscs` adds "Set preference for the discs of N albums" ("display" | "hide"), several albums only.
// `canUse(key, value)` lets a single editor grey the layers a field doesn't have; `withTracks` shows the tracks-of-albums group.
ColumnLayout {
    id: root
    property string kind: "album"
    property int count: 2
    property var prefs: ({})
    property bool withTracks: true
    property bool withDiscs: false
    property var canUse: function (key, value) { return true; }
    signal setPref(string key, string value)
    signal clearPref(string key)

    readonly property bool isAlbum: kind === "album"
    readonly property string noun: isAlbum ? (count === 1 ? "album" : "albums") : (count === 1 ? "track" : "tracks")
    readonly property var rows: isAlbum ? albumRows : trackRows
    readonly property var fileOpts: [{ v: "meta", t: "Prefer Roon" }, { v: "file", t: "Prefer file" }]
    readonly property var importOpts: [{ v: "modification", t: "Prefer file modification date" }, { v: "creation", t: "Prefer file creation date" }, { v: "roon", t: "Prefer Roon import time" }]
    readonly property var albumRows: [
        { key: "mainImage", label: "Artwork", opts: [{ v: "meta", t: "Prefer Roon" }, { v: "file", t: "Prefer file" }, { v: "base", t: "Prefer best" }] },
        { key: "title", label: "Title", opts: fileOpts }, { key: "performedBy", label: "Album artist", opts: fileOpts },
        { key: "originalReleaseDate", label: "Original release date", opts: fileOpts }, { key: "releaseDate", label: "Release date", opts: fileOpts },
        { key: "compilation", label: "Compilation", opts: fileOpts }, { key: "labels", label: "Labels", opts: fileOpts },
        { key: "country", label: "Release country", opts: fileOpts }, { key: "productCode", label: "Product code", opts: fileOpts },
        { key: "catalogNumber", label: "Catalog number", opts: fileOpts }]
    readonly property var albumTrackRows: [
        { key: "trackTitle", label: "Track's title", opts: fileOpts }, { key: "trackTrackNumber", label: "Track's Track number", opts: fileOpts },
        { key: "trackMediaNumber", label: "Track's Media number", opts: fileOpts }, { key: "trackPerformanceLocation", label: "Track's Recording location", opts: fileOpts },
        { key: "trackPerformanceStartDate", label: "Track's Recording start date", opts: fileOpts },
        { key: "trackPerformanceEndDate", label: "Track's Recording end date", opts: fileOpts },
        { key: "trackImportDate", label: "Track's import date", opts: importOpts }]
    readonly property var trackRows: [
        { key: "title", label: "Title", opts: fileOpts }, { key: "mediaNumber", label: "Media number", opts: fileOpts },
        { key: "trackNumber", label: "Track number", opts: fileOpts }, { key: "performanceLocation", label: "Recording location", opts: fileOpts },
        { key: "performanceStartDate", label: "Recording start date", opts: fileOpts }, { key: "performanceEndDate", label: "Recording end date", opts: fileOpts },
        { key: "live", label: "Live", opts: fileOpts }, { key: "importDate", label: "Import date", opts: importOpts }]

    spacing: Kirigami.Units.smallSpacing

    Controls.Label {
        Layout.fillWidth: true
        text: "Roon uses data from its own metadata databases and your files to present you with the data you see. If you prefer some fields to come from files vs Roon, you can set that up here."
        wrapMode: Text.Wrap
        font: Ui.smallFont
        color: Kirigami.Theme.disabledTextColor
    }
    Controls.Label {
        Layout.topMargin: Kirigami.Units.smallSpacing
        Layout.fillWidth: true
        text: "Set preference for " + root.count + " " + (root.isAlbum ? "albums" : "tracks") + ":"
        font.weight: Font.DemiBold
        wrapMode: Text.Wrap
    }
    Repeater {
        model: root.rows
        delegate: PrefRow { required property var modelData; row: modelData }
    }
    Controls.Label {
        Layout.topMargin: Kirigami.Units.largeSpacing
        Layout.fillWidth: true
        visible: root.isAlbum && root.withTracks
        text: "Set preference for the tracks of " + root.count + " albums"
        font.weight: Font.DemiBold
        wrapMode: Text.Wrap
    }
    Repeater {
        model: root.isAlbum && root.withTracks ? root.albumTrackRows : []
        delegate: PrefRow { required property var modelData; row: modelData }
    }
    Controls.Label {
        Layout.topMargin: Kirigami.Units.largeSpacing
        Layout.fillWidth: true
        visible: root.isAlbum && root.withDiscs
        text: "Set preference for the discs of " + root.count + " " + root.noun + ":"
        font.weight: Font.DemiBold
        wrapMode: Text.Wrap
    }
    PrefRow {
        visible: root.isAlbum && root.withDiscs
        row: ({ key: "displayDiscMetadata", label: "Disc metadata", opts: [{ v: "display", t: "Display" }, { v: "hide", t: "Hide" }] })
    }

    // One field: its label, the links, and the checkmark that clears the choice.
    component PrefRow: ColumnLayout {
        id: pr
        property var row
        readonly property string current: root.prefs[pr.row.key] || ""
        Layout.fillWidth: true
        spacing: 0
        Controls.Label { Layout.fillWidth: true; text: pr.row.label; wrapMode: Text.Wrap }
        Flow {
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing
            Repeater {
                model: pr.row.opts
                delegate: Controls.Button {
                    required property var modelData
                    flat: true
                    checkable: true
                    checked: pr.current === modelData.v
                    enabled: root.canUse(pr.row.key, modelData.v)
                    text: modelData.t
                    onClicked: root.setPref(pr.row.key, modelData.v)
                }
            }
            Controls.ToolButton {
                visible: pr.current !== ""
                icon.name: "dialog-ok-apply"
                display: Controls.AbstractButton.IconOnly
                text: "Clear"
                Controls.ToolTip.text: "Clear"
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                onClicked: root.clearPref(pr.row.key)
            }
        }
    }
}
