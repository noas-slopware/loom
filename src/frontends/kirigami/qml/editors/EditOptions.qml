import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// The Options tab of Roon's editors ("Album options" / "Track options"): identify the album, "Missing or extra tracks" / "Group tracks",
// "Merge albums", "Group alternate versions", "Visibility in Roon" (Hide / Unhide), "Your file(s)" (Rescan, Re-identify, Re-analyze),
// "Delete albums / tracks" and "Revert edits...". The host (the editor dialog) keeps the leave guard: host.leave(fn) runs fn once
// unsaved changes were given up, host.closeEditor() closes the editor, host.askRevert() opens the Revert edits dialog.
ColumnLayout {
    id: root
    property var host
    property string kind: "album"           // album | track | work
    property var oids: []
    property bool single: true
    property bool hasFile: true             // local files: the "Your file" group
    property bool canRevert: false          // single editors
    readonly property bool isAlbum: kind === "album"
    readonly property bool isWork: kind === "work"
    readonly property string noun: isAlbum ? (single ? "album" : "albums") : (single ? "track" : "tracks")
    readonly property string these: isAlbum && single ? "This album" : "these " + (isAlbum ? "albums" : "tracks")
    spacing: Kirigami.Units.largeSpacing

    function send(op, extra) { Roon.muse(op, Object.assign({ kind: root.kind, oids: root.oids }, extra || ({}))); }
    function openAlbumizer(args) { if (Router.window) Router.window.openAlbumizer(args); }

    // A heading, a button and Roon's sentence under or beside it.
    component OptRow: GridLayout {
        id: rr
        property string heading: ""
        property string label: ""
        property string icon: ""
        property string text: ""
        signal triggered()
        columns: root.host && root.host.sheet ? 1 : 2
        rowSpacing: Kirigami.Units.smallSpacing
        columnSpacing: Kirigami.Units.largeSpacing
        Layout.fillWidth: true
        Controls.Button {
            Layout.preferredWidth: Kirigami.Units.gridUnit * 14
            Layout.alignment: Qt.AlignTop
            icon.name: rr.icon
            text: rr.label
            onClicked: rr.triggered()
        }
        Controls.Label {
            Layout.fillWidth: true
            text: rr.text
            wrapMode: Text.Wrap
            font: Ui.smallFont
            color: Kirigami.Theme.disabledTextColor
        }
    }
    component Head: Kirigami.Heading {
        Layout.fillWidth: true
        Layout.topMargin: Kirigami.Units.smallSpacing
        level: 4
        wrapMode: Text.Wrap
    }

    // ---- album: identify, missing or extra tracks / merge, alternate versions
    ColumnLayout {
        Layout.fillWidth: true
        visible: root.isAlbum && root.single
        spacing: Kirigami.Units.largeSpacing
        OptRow {
            label: "Identify album"
            icon: "edit-find"
            text: "Search Roon's database to find a better match for This album."
            onTriggered: root.host.leave(() => { const o = root.oids[0]; root.host.closeEditor(); if (Router.window) Router.window.openIdentify(o); })
        }
        Head { text: "Missing or extra tracks" }
        OptRow {
            label: "Group tracks"
            icon: "view-group"
            text: "It's possible that some tracks were separated from This album during identification. Don't worry, you can easily find those tracks and group them all together."
            onTriggered: root.host.leave(() => { const o = root.oids; root.host.closeEditor(); root.openAlbumizer({ albums: o }); })
        }
    }
    ColumnLayout {
        Layout.fillWidth: true
        visible: root.isAlbum && !root.single
        spacing: Kirigami.Units.largeSpacing
        OptRow {
            label: "Merge albums"
            icon: "merge"
            text: "Merges the selected albums into one new album."
            onTriggered: root.host.leave(() => { const o = root.oids; root.host.closeEditor(); root.openAlbumizer({ albums: o }); })
        }
        OptRow {
            label: "Group alternate versions"
            icon: "view-group"
            text: "Groups multiple versions of the same album so they appear as a single cover in Roon. You can still access every version of the album by clicking “Other versions of this album”."
            onTriggered: root.host.leave(() => { const o = root.oids; root.host.closeEditor(); Roon.muse("versionsGroup", { oids: o }); })
        }
    }
    // ---- track: group tracks
    OptRow {
        visible: root.kind === "track"
        label: root.single ? "Group track" : "Group tracks"
        icon: "view-group"
        text: "Opens the track grouping editor, where you can confirm the track list and create a new album."
        onTriggered: root.host.leave(() => { const o = root.oids; root.host.closeEditor(); root.openAlbumizer({ tracks: o }); })
    }

    // ---- visibility (Hide / Unhide close the editor)
    ColumnLayout {
        Layout.fillWidth: true
        visible: !root.isWork
        spacing: Kirigami.Units.largeSpacing
        Head { text: "Visibility in Roon" }
        OptRow {
            label: "Hide " + root.noun
            icon: "view-hidden"
            text: root.isAlbum ? "Sets these albums as hidden. By default, hidden albums are not shown in Roon, although this can be changed from Settings."
                               : "Sets these tracks as hidden. Hidden tracks are not shown in Roon by default, although this can be changed from Settings."
            onTriggered: { root.send("libHide", { hide: true }); root.host.closeEditor(); }
        }
        OptRow {
            label: "Unhide " + root.noun
            icon: "view-visible"
            text: root.isAlbum ? "Unhides albums you’ve previously hidden in Roon. To see all hidden albums, visit Settings."
                               : "Unhides tracks you’ve previously hidden in Roon. To see all hidden tracks, visit Settings."
            onTriggered: { root.send("libHide", { hide: false }); root.host.closeEditor(); }
        }
    }

    // ---- your file(s)
    ColumnLayout {
        Layout.fillWidth: true
        visible: !root.isWork && root.hasFile
        spacing: Kirigami.Units.largeSpacing
        Head { text: root.single ? "Your file" : "Your files" }
        OptRow {
            label: "Rescan " + root.noun
            icon: "view-refresh"
            text: root.isAlbum ? "Rescans the selected albums for changes to file tags and embedded artwork. This will also scan for cover art saved in the same folder as the album."
                               : "Checks for updated information in your file tags. This will also scan for updated cover art embedded in your files or saved in the same folder."
            onTriggered: { root.send("libReScan"); root.host.closeEditor(); }
        }
        OptRow {
            label: "Re-identify " + root.noun
            icon: "edit-find"
            text: "Tries to match " + root.these + " to Roon’s database, just like a new import. This will not affect any edits you’ve made previously."
            onTriggered: { root.send("libReIdentify"); root.host.closeEditor(); }
        }
        OptRow {
            label: "Re-analyze " + root.noun
            icon: "tools-check-spelling"
            text: root.isAlbum ? "Re-analyzes the selected tracks for corruption and queues them for another round of audio analysis."
                               : "Re-analyzes these files for corruption and queues them for a fresh round of audio analysis."
            onTriggered: { root.send("libReAnalyze"); root.host.closeEditor(); }
        }
    }

    // ---- delete
    OptRow {
        visible: !root.isWork
        label: "Delete " + root.noun
        icon: "edit-delete"
        text: "Permanently deletes files from your hard drive. Tracks from streaming services will be removed from your favorites on the streaming service, and will no longer appear in your Roon library."
        onTriggered: { const k = root.kind, o = root.oids; root.host.closeEditor(); Roon.muse("previewDelete", { kind: k, oids: o }); }
    }

    // ---- revert edits (single editors; the multi editor's edits are not layered)
    OptRow {
        visible: root.canRevert
        label: "Revert edits..."
        icon: "edit-undo"
        text: ""
        onTriggered: root.host.askRevert()
    }
}
