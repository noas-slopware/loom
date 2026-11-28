import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's Displays (DMS DisplaysDialog): show the current zone's Now Playing on a Roon display
// (Web display, Chromecast); each row says where it shows now. Plus the Core's Web display URL.
// Roon.displays: [{ oid, name, type, enabled, activeOnCurrent, activeZoneName }].
Kirigami.Dialog {
    id: root
    title: "Displays"
    preferredWidth: Kirigami.Units.gridUnit * 26
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [ Kirigami.Action { text: "Done"; icon.name: "dialog-ok"; onTriggered: root.close() } ]

    ColumnLayout {
        spacing: 0
        Controls.Label {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            visible: !!Roon.currentZone.name
            text: "Send now playing from " + (Roon.currentZone.name || "") + " to a display."
            wrapMode: Text.Wrap
            color: Kirigami.Theme.disabledTextColor
        }
        Controls.Label {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            visible: (Roon.displays || []).length === 0
            text: "No displays found. Open the Web display URL below in a browser or enable a Chromecast in Roon."
            wrapMode: Text.Wrap
        }
        Repeater {
            model: Roon.displays || []
            delegate: Controls.SwitchDelegate {
                id: dr
                required property var modelData
                Layout.fillWidth: true
                checked: !!modelData.activeOnCurrent
                onToggled: Roon.setDisplayActive(modelData.oid, checked)
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    Kirigami.Icon {
                        Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                        Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                        source: dr.modelData.type === "Chromecast" ? "video-television" : "video-display"
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Controls.Label { Layout.fillWidth: true; text: dr.modelData.name || ""; elide: Text.ElideRight }
                        Controls.Label {
                            Layout.fillWidth: true
                            text: dr.modelData.activeOnCurrent ? "Showing now · " + dr.modelData.type
                                : dr.modelData.activeZoneName ? "Showing " + dr.modelData.activeZoneName + " · " + dr.modelData.type
                                : (dr.modelData.type || "")
                            font: Ui.smallFont
                            color: Kirigami.Theme.disabledTextColor
                            elide: Text.ElideRight
                        }
                    }
                    Item { Layout.preferredWidth: Kirigami.Units.gridUnit * 2.5 }
                }
            }
        }
        Kirigami.Separator { Layout.fillWidth: true; visible: Roon.webDisplayUrl !== "" }
        RowLayout {
            visible: Roon.webDisplayUrl !== ""
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            spacing: Kirigami.Units.largeSpacing
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0
                Controls.Label { text: "Web display URL"; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
                Kirigami.SelectableLabel { Layout.fillWidth: true; text: Roon.webDisplayUrl }
            }
            Controls.Button {
                icon.name: "document-open-remote"
                text: "Open"
                onClicked: Qt.openUrlExternally(Roon.webDisplayUrl)
            }
        }
    }
}
