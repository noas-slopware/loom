import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// One track's lyrics, credits or file info (Roon.trackSheet), as Roon's windows:
//   win_track_credits: "Track credits for" + title, "on " + the album (a link), "by" + the main performers, "Sort by"
//     Name / Role, two columns ("Composers and performers" and "Production", or "Credits" and "Release information" by
//     role); a "Label" role opens the album browser filtered to that label.
//   win_lyrics: size drop-down (Normal / Large / Extra-large text size), the byline, "Lyrics Licensed & Provided by
//     LyricFind" with its link.
//   dialog_extended_track_info ("File info" / "<service> info"): source, path with copy and open-location, format, sample
//     rate, bits per sample, channels, created, modified, added, file comment, corrupt, volume leveling, "File tags",
//     "Track not in your library", "View on <service>"; "No info" when the Core sent nothing.
SheetDialog {
    id: root
    property var s: ({})
    property string sortBy: "Name"
    property int textSize: 0                    // 0 normal, 1 large, 2 extra-large
    readonly property var file: s.file || null
    readonly property var f: s.file || ({})

    title: s.kind === "credits" ? "Track credits for " + (s.title || "")
           : s.kind === "info" ? (s.heading || "File info") + " · " + (s.title || "")
           : (s.title || "")
    preferredWidth: Kirigami.Units.gridUnit * (s.kind === "credits" ? 34 : 26)
    preferredHeight: Kirigami.Units.gridUnit * 30
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    footerActions: [
        Kirigami.Action {
            visible: !!root.s.url
            text: "View on " + (root.s.service || "the service")
            icon.name: "internet-services"
            onTriggered: Qt.openUrlExternally(root.s.url)
        },
        Kirigami.Action {
            visible: root.s.kind === "info" && !!root.file
            text: "File tags"
            icon.name: "tag"
            onTriggered: tagsDialog.open()
        },
        Kirigami.Action { text: "Close"; icon.name: "dialog-close"; onTriggered: root.close() }
    ]
    onClosed: Roon.setTrackSheet({})

    Connections {
        target: Roon
        function onTrackSheetChanged() {
            const t = Roon.trackSheet || ({});
            if (t.kind) {
                root.s = t;
                if (!root.visible)
                    root.open();
            }
        }
    }

    readonly property real bodyWidth: Math.min(preferredWidth, (Router.window ? Router.window.width : 800) - Kirigami.Units.gridUnit * 3) - padding * 2
    readonly property var sizes: ["Normal text size", "Large text size", "Extra-large text size"]
    readonly property var fileDate: iso => iso ? new Date(iso).toLocaleString(Qt.locale(), Locale.ShortFormat) : ""
    function copyPath(text) {
        clip.text = text;
        clip.selectAll();
        clip.copy();
        if (Router.window) Router.window.showPassiveNotification("Copied to clipboard");
    }
    // Roon: a click on a "Label" role builds the album focus with the label and opens the album browser.
    function openLabel(name) {
        root.close();
        Roon.setAlbumsView({ focus: [{ column: "labels", id: name, text: name, exclude: false }], favorites: false, filter: "" });
        if (Router.window) Router.window.showPage("albums", "");
    }
    // The credits as the two columns of win_track_credits.
    readonly property var creditRows: (s.credits || []).slice().sort((x, y) => String(sortBy === "Role" ? x.role : x.name).localeCompare(String(sortBy === "Role" ? y.role : y.name)))
    readonly property var columnsOfCredits: sortBy === "Role"
        ? [{ title: "Credits", rows: creditRows.map(c => ({ name: c.name, key: c.key, role: c.role })) },
           { title: "Release information", rows: (s.releaseInformation || []).map(r => ({ name: r.name, role: r.role, label: !!r.label })) }]
        : [{ title: "Composers and performers", rows: creditRows.filter(c => c.section !== "Production").map(c => ({ name: c.name, key: c.key, role: c.role })) },
           { title: "Production", rows: creditRows.filter(c => c.section === "Production").map(c => ({ name: c.name, key: c.key, role: c.role })) }]

    // The dialog's only item: Kirigami.Dialog gives its width to the first one, and scrolls by the height of a single one.
    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        TextEdit { id: clip; visible: false }

        // ------------------------------------------------------------------ lyrics
        RowLayout {
            visible: root.s.kind === "lyrics"
            Layout.fillWidth: true
            Item { Layout.fillWidth: true }
            Controls.ComboBox {
                model: root.sizes
                currentIndex: root.textSize
                onActivated: i => root.textSize = i
            }
        }
        Kirigami.SelectableLabel {
            visible: root.s.kind === "lyrics"
            Layout.fillWidth: true
            Layout.maximumWidth: root.bodyWidth
            horizontalAlignment: Text.AlignHCenter
            text: root.s.text || "No lyrics available."
            wrapMode: Text.Wrap
            font.pointSize: Kirigami.Theme.defaultFont.pointSize * [1.1, 1.4, 1.8][root.textSize]
        }
        Controls.Label {
            visible: root.s.kind === "lyrics" && !!root.s.byline
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            text: root.s.byline || ""
            color: Kirigami.Theme.disabledTextColor
        }
        Controls.Label {
            visible: root.s.kind === "lyrics" && !!root.s.licensedBy
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            text: root.s.licensedBy || ""
            color: Kirigami.Theme.disabledTextColor
        }
        Controls.Label {
            visible: root.s.kind === "lyrics" && !!root.s.licenseUrl
            Layout.alignment: Qt.AlignHCenter
            text: root.s.licenseUrl || ""
            color: Kirigami.Theme.linkColor
            font.underline: lfHover.hovered
            HoverHandler { id: lfHover; cursorShape: Qt.PointingHandCursor }
            TapHandler { onTapped: Qt.openUrlExternally(root.s.licenseUrl) }
        }

        // ------------------------------------------------------------------ file info
        // The facts of dialog_extended_track_info when the Core sent them (one track).
        ColumnLayout {
            visible: root.s.kind === "info" && !!root.file
            Layout.fillWidth: true
            spacing: Kirigami.Units.smallSpacing
            readonly property var rows: [
                { label: "Source", value: f.source === "local" ? "Local" : (f.source || "") },
                { label: "Format", value: f.formatText || f.format || "" },
                { label: "Sample rate", value: f.sampleRate ? (f.sampleRate / 1000) + " kHz" : "" },
                { label: "Bits per sample", value: f.bitsPerSample ? String(f.bitsPerSample) : "" },
                { label: "Channels", value: f.channels ? String(f.channels) : "" },
                { label: "Created", value: root.fileDate(f.created) },
                { label: "Modified", value: root.fileDate(f.modified) },
                { label: "Added", value: root.fileDate(f.added) },
                { label: "File comment", value: f.comment || "" },
                { label: "Corrupt", value: f.corrupt ? "Yes" : "" },
                { label: f.volumeLeveling && f.volumeLeveling.label ? f.volumeLeveling.label : "", value: "" },
                { label: "Track gain", value: f.volumeLeveling && f.volumeLeveling.trackGainDb !== null && f.volumeLeveling.trackGainDb !== undefined ? f.volumeLeveling.trackGainDb + " dB" : "" },
                { label: "Album gain", value: f.volumeLeveling && f.volumeLeveling.albumGainDb !== null && f.volumeLeveling.albumGainDb !== undefined ? f.volumeLeveling.albumGainDb + " dB" : "" },
                { label: "Dynamic range (R128)", value: f.loudnessRange !== null && f.loudnessRange !== undefined ? String(Math.round(f.loudnessRange * 10) / 10) : "" }
            ].filter(r => r.label !== "" && (r.value !== "" || r.label.indexOf("Volume leveling") === 0))
            Controls.Label { text: f.inLibrary ? "Storage location" : "Path to file"; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont; visible: !!f.path }
            Kirigami.SelectableLabel { Layout.fillWidth: true; visible: !!f.path; text: f.path || ""; wrapMode: TextEdit.WrapAnywhere }
            Flow {
                visible: !!f.path
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                Controls.Button { text: "Copy file path to clipboard"; icon.name: "edit-copy"; onClicked: root.copyPath(f.localPath || f.path) }
                Controls.Button { visible: !!f.localPath; text: "Open file location"; icon.name: "folder-open"; onClicked: Qt.openUrlExternally("file://" + (f.directory && f.localPath ? f.localPath.substring(0, f.localPath.lastIndexOf("/")) : f.localPath)) }
            }
            Repeater {
                model: parent.rows
                delegate: ColumnLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 0
                    Controls.Label { text: modelData.label; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
                    Controls.Label { visible: modelData.value !== ""; Layout.fillWidth: true; text: modelData.value; wrapMode: Text.WrapAnywhere }
                }
            }
            Controls.Label { visible: !f.inLibrary; text: "Track not in your library"; color: Kirigami.Theme.neutralTextColor }
            Controls.Label { visible: parent.rows.length === 0 && !f.path; text: "No info"; color: Kirigami.Theme.disabledTextColor }
        }
        // The plain rows (a selection of several tracks, or a Core that sent no `file`).
        Repeater {
            model: root.s.kind === "info" && !root.file ? (root.s.rows || []) : []
            delegate: ColumnLayout {
                required property var modelData
                Layout.fillWidth: true
                spacing: 0
                Controls.Label { text: modelData.label || ""; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
                Kirigami.SelectableLabel {
                    Layout.fillWidth: true
                    Layout.maximumWidth: root.bodyWidth
                    text: modelData.value || ""
                    wrapMode: TextEdit.WrapAnywhere
                }
            }
        }
        Controls.Label {
            visible: root.s.kind === "info" && !root.file && (root.s.rows || []).length === 0
            text: "No info"
            color: Kirigami.Theme.disabledTextColor
        }

        // ------------------------------------------------------------------ credits
        Controls.Label {
            visible: root.s.kind === "credits" && !!root.s.albumTitle
            Layout.fillWidth: true
            wrapMode: Text.Wrap
            textFormat: Text.RichText
            text: "<a href=\"loom://album/" + encodeURIComponent(root.s.albumKey || "") + "\" style=\"color:" + Kirigami.Theme.linkColor + "; text-decoration:none;\">on "
                  + String(root.s.albumTitle || "").replace(/&/g, "&amp;").replace(/</g, "&lt;") + "</a>"
            onLinkActivated: link => { root.close(); Router.open(link); }
        }
        LinkLine {
            visible: root.s.kind === "credits" && (root.s.mainPerformers || []).length > 0
            Layout.fillWidth: true
            label: "by"
            links: root.s.mainPerformers || []
            kind: "artist"
            color: Kirigami.Theme.textColor
            onActivated: root.close()
        }
        RowLayout {
            visible: root.s.kind === "credits"
            Controls.Label { text: "Sort by" }
            Controls.ComboBox {
                model: ["Name", "Role"]
                currentIndex: root.sortBy === "Role" ? 1 : 0
                onActivated: i => root.sortBy = i === 1 ? "Role" : "Name"
            }
        }
        GridLayout {
            visible: root.s.kind === "credits"
            Layout.fillWidth: true
            columns: root.bodyWidth > Kirigami.Units.gridUnit * 28 ? 2 : 1
            columnSpacing: Kirigami.Units.gridUnit
            rowSpacing: Kirigami.Units.largeSpacing
            Repeater {
                model: root.s.kind === "credits" ? root.columnsOfCredits : []
                delegate: ColumnLayout {
                    id: col
                    required property var modelData
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignTop
                    Layout.preferredWidth: 1
                    spacing: 0
                    Kirigami.Heading { visible: col.modelData.rows.length > 0; Layout.fillWidth: true; level: 4; text: col.modelData.title; wrapMode: Text.Wrap; Layout.bottomMargin: Kirigami.Units.smallSpacing }
                    Repeater {
                        model: col.modelData.rows
                        delegate: Controls.ItemDelegate {
                            id: cr
                            required property var modelData
                            Layout.fillWidth: true
                            Layout.leftMargin: -Kirigami.Units.largeSpacing
                            Layout.rightMargin: -Kirigami.Units.largeSpacing
                            enabled: !!modelData.key || !!modelData.label
                            onClicked: {
                                if (modelData.label) {
                                    root.openLabel(modelData.name);
                                    return;
                                }
                                const k = modelData.key;
                                root.close();
                                if (k) Router.go("artist", k);
                            }
                            contentItem: ColumnLayout {
                                spacing: 0
                                Controls.Label {
                                    Layout.fillWidth: true
                                    text: cr.modelData.name || ""
                                    elide: Text.ElideRight
                                    color: cr.modelData.key || cr.modelData.label ? Kirigami.Theme.linkColor : Kirigami.Theme.textColor
                                }
                                Controls.Label {
                                    Layout.fillWidth: true
                                    visible: text !== ""
                                    text: cr.modelData.role || ""
                                    color: Kirigami.Theme.disabledTextColor
                                    font: Ui.smallFont
                                    elide: Text.ElideRight
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // "File tags" (dialog_file_tags): the file's tag keys and values.
    SheetDialog {
        id: tagsDialog
        parent: Controls.Overlay.overlay
        title: "File tags"
        preferredWidth: Kirigami.Units.gridUnit * 26
        standardButtons: Kirigami.Dialog.Close
        ColumnLayout {
            spacing: Kirigami.Units.smallSpacing
            Repeater {
                model: root.file ? (root.file.fileTags || []) : []
                delegate: ColumnLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 0
                    Controls.Label { text: modelData.key; color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont }
                    Kirigami.SelectableLabel { Layout.fillWidth: true; text: modelData.value || ""; wrapMode: TextEdit.WrapAnywhere }
                }
            }
            Controls.Label { visible: !root.file || (root.file.fileTags || []).length === 0; text: "No info"; color: Kirigami.Theme.disabledTextColor }
        }
    }
}
