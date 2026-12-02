import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// The Discography tab's Recordings view (DT-69, Roon's `recording` rows): the cover, the work's title, "Performed by",
// "Composed by", "Conducted by", "Featuring", "Performed at" / "Performed" with the place and date, "Appears on" + the
// album, the date the sort uses, the length and a More menu. A click plays the performance.
ColumnLayout {
    id: root
    property var ar: ({})
    readonly property var rows: ar.recordings || []
    spacing: 0

    Controls.BusyIndicator {
        Layout.alignment: Qt.AlignHCenter
        visible: !!root.ar.recordingsLoading && root.rows.length === 0
        running: visible
    }
    EmptyState {
        Layout.fillWidth: true
        visible: !!root.ar.recordingsStatusText
        iconName: "dialog-warning"
        text: root.ar.recordingsStatusText || ""
    }
    EmptyState {
        Layout.fillWidth: true
        visible: !root.ar.recordingsStatusText && !root.ar.recordingsLoading && root.rows.length === 0
        iconName: "media-optical-audio"
        text: "No recordings match."
    }

    Repeater {
        model: root.rows
        delegate: Controls.ItemDelegate {
            id: rec
            required property var modelData
            Layout.fillWidth: true
            onPressed: hold.consumed = false
            onClicked: if (!hold.consumed && (modelData.oids || []).length > 0) Roon.muse("playSelection", { kind: "track", oids: modelData.oids, how: "now" })
            ContextTrigger {
                id: hold
                menuKind: "track"
                menuOid: (rec.modelData.oids || [])[0] || ""
                menuContext: "search"
                menuHint: ({ title: rec.modelData.title || "", subtitle: rec.modelData.performedBy || "", image: rec.modelData.image || "" })
            }
            contentItem: RowLayout {
                spacing: Kirigami.Units.largeSpacing
                CoverImage {
                    Layout.alignment: Qt.AlignTop
                    Layout.preferredWidth: Kirigami.Units.gridUnit * 3.4
                    Layout.preferredHeight: Layout.preferredWidth
                    imageKey: rec.modelData.image || ""
                    requestSize: 160
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: Ui.textGap
                    Controls.Label { Layout.fillWidth: true; text: rec.modelData.title || ""; elide: Text.ElideRight; font.weight: Font.DemiBold }
                    LinkLine {
                        Layout.fillWidth: true
                        visible: (rec.modelData.performedByPeople || []).length > 0
                        label: "Performed by"
                        links: rec.modelData.performedByPeople || []
                        secondary: true
                        font: Ui.smallFont
                    }
                    Controls.Label {
                        Layout.fillWidth: true
                        visible: (rec.modelData.performedByPeople || []).length === 0 && !!rec.modelData.performedBy
                        text: "Performed by " + (rec.modelData.performedBy || "")
                        color: Kirigami.Theme.disabledTextColor
                        font: Ui.smallFont
                        elide: Text.ElideRight
                    }
                    Controls.Label { Layout.fillWidth: true; visible: !!rec.modelData.composedBy; text: "Composed by " + (rec.modelData.composedBy || ""); color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont; elide: Text.ElideRight }
                    Controls.Label { Layout.fillWidth: true; visible: !!rec.modelData.conductedBy; text: "Conducted by " + (rec.modelData.conductedBy || ""); color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont; elide: Text.ElideRight }
                    Controls.Label { Layout.fillWidth: true; visible: !!rec.modelData.featuring; text: "Featuring " + (rec.modelData.featuring || ""); color: Kirigami.Theme.disabledTextColor; font: Ui.smallFont; elide: Text.ElideRight }
                    Controls.Label {
                        Layout.fillWidth: true
                        visible: !!rec.modelData.performedText
                        text: (rec.modelData.performedLabel || "Performed") + " " + (rec.modelData.performedText || "")
                        color: Kirigami.Theme.disabledTextColor
                        font: Ui.smallFont
                        elide: Text.ElideRight
                    }
                    LinkLine {
                        Layout.fillWidth: true
                        visible: !!rec.modelData.albumKey
                        label: "Appears on"
                        kind: "album"
                        links: rec.modelData.albumKey ? [{ key: rec.modelData.albumKey, name: rec.modelData.appearsOn || rec.modelData.album || "" }] : []
                        font: Ui.smallFont
                        wrapMode: Text.NoWrap
                        elide: Text.ElideRight
                        maximumLineCount: 1
                    }
                }
                Controls.Label {
                    visible: !!rec.modelData.dateText
                    text: rec.modelData.dateText || ""
                    color: Kirigami.Theme.disabledTextColor
                }
                Controls.Label {
                    text: Ui.formatTime(rec.modelData.length)
                    color: Kirigami.Theme.disabledTextColor
                    font.features: { "tnum": 1 }
                }
                Controls.ToolButton {
                    icon.name: "overflow-menu"
                    text: "More"
                    display: Controls.AbstractButton.IconOnly
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: text
                    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                    onClicked: Router.window.openContextMenu("track", (rec.modelData.oids || [])[0] || "", {
                        context: "search", title: rec.modelData.title || "", subtitle: rec.modelData.performedBy || "", image: rec.modelData.image || "" })
                }
            }
        }
    }
    Controls.Button {
        Layout.alignment: Qt.AlignHCenter
        visible: !!root.ar.recordingsMore && !root.ar.recordingsLoading
        flat: true
        text: "Show more"
        icon.name: "arrow-down"
        onClicked: Roon.muse("artistRecordingsMore", {})
    }
}
