import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// The queue menu's Export. Roon copies each audio file into a folder you pick, re-tags it and names it
// "<album artist>/<album>/<NN title>.<ext>". loomd asks the Core for the files and does the naming
// (Roon.exportInfo: { scope, loading, failed, count, tracks:[{ title, artist, album, format, filePath,
// outputPath, ...}], manifestCsv }); copying and re-tagging are not done by Loom, so this shows what Roon
// would export and offers the list to copy.
Kirigami.Dialog {
    id: root
    readonly property var info: Roon.exportInfo || ({})
    readonly property var tracks: info.tracks || []
    title: "Export"
    preferredWidth: Kirigami.Units.gridUnit * 34
    padding: 0
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action {
            text: "Copy list"
            icon.name: "edit-copy"
            enabled: root.tracks.length > 0
            onTriggered: { clip.text = root.info.manifestCsv || ""; clip.selectAll(); clip.copy(); root.close(); }
        },
        Kirigami.Action { text: "Close"; icon.name: "dialog-close"; onTriggered: root.close() }
    ]
    onClosed: Roon.clearExportInfo()

    ColumnLayout {
        TextEdit { id: clip; visible: false }
        spacing: 0
        Controls.Label {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            Layout.preferredWidth: Kirigami.Units.gridUnit * 30
            wrapMode: Text.Wrap
            color: Kirigami.Theme.disabledTextColor
            text: root.info.loading ? "Exporting"
                : root.info.failed ? "Export failed to complete"
                : (root.info.count === 1 ? "1 track" : (root.info.count || 0) + " tracks") + " would be exported. Loom lists the files and the names Roon gives them; "
                  + "it doesn't copy or re-tag them. Copy the list to do that with your own tools."
        }
        Controls.BusyIndicator { visible: !!root.info.loading; running: visible; Layout.alignment: Qt.AlignHCenter }
        ListView {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(Kirigami.Units.gridUnit * 20, contentHeight)
            clip: true
            model: root.tracks
            boundsBehavior: Flickable.StopAtBounds
            Controls.ScrollBar.vertical: Controls.ScrollBar {}
            delegate: Controls.ItemDelegate {
                required property var modelData
                width: ListView.view.width
                contentItem: ColumnLayout {
                    spacing: 0
                    Controls.Label { Layout.fillWidth: true; text: modelData.outputPath || modelData.title || ""; elide: Text.ElideMiddle }
                    Controls.Label {
                        Layout.fillWidth: true
                        text: (modelData.remote ? "Download: " + (modelData.httpPath || "") : modelData.filePath || "") + (modelData.format ? " · " + modelData.format : "")
                        elide: Text.ElideMiddle
                        font: Ui.smallFont
                        color: Kirigami.Theme.disabledTextColor
                    }
                }
            }
        }
    }
}
