import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Lyrics, credits or file info ("View file info…" / "View TIDAL info…") of one track
// (Roon.trackSheet), as Roon's sheet: credits open the person, file info values can be selected
// (paths get copied), and "View on <service>" opens the track there.
Kirigami.Dialog {
    id: root
    property var s: ({})

    title: (s.kind === "credits" ? "Credits · " : s.kind === "info" ? (s.heading || "File info") + " · " : "Lyrics · ") + (s.title || "")
    preferredWidth: Kirigami.Units.gridUnit * 26
    preferredHeight: Kirigami.Units.gridUnit * 30
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action {
            visible: !!root.s.url
            text: "View on " + (root.s.service || "the service")
            icon.name: "internet-services"
            onTriggered: Qt.openUrlExternally(root.s.url)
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

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        Layout.maximumWidth: root.bodyWidth
        implicitWidth: root.bodyWidth

        Kirigami.SelectableLabel {
            visible: root.s.kind === "lyrics"
            Layout.fillWidth: true
            Layout.maximumWidth: root.bodyWidth
            text: root.s.text || "No lyrics available."
            wrapMode: Text.Wrap
            font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.1
        }
        Controls.Label {
            visible: root.s.kind === "lyrics" && !!root.s.footer
            Layout.fillWidth: true
            text: "Lyrics by " + (root.s.footer || "")
            color: Kirigami.Theme.disabledTextColor
        }

        Repeater {
            model: root.s.kind === "info" ? (root.s.rows || []) : []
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

        Repeater {
            model: root.s.kind === "credits" ? (root.s.credits || []) : []
            delegate: Controls.ItemDelegate {
                id: cr
                required property var modelData
                Layout.fillWidth: true
                Layout.leftMargin: -Kirigami.Units.largeSpacing
                Layout.rightMargin: -Kirigami.Units.largeSpacing
                onClicked: {
                    const k = modelData.key;
                    root.close();
                    if (k) Router.go("artist", k);
                }
                contentItem: ColumnLayout {
                    spacing: 0
                    Controls.Label { Layout.fillWidth: true; text: cr.modelData.name || ""; elide: Text.ElideRight }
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
