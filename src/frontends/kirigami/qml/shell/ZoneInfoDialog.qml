import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's "Zone info" (win_endpoint_description): a grouped zone's "Grouped zone name" (renameAudioZone on Enter; empty
// goes back to the default name), then under "Zones" each endpoint with its type text, device line, interface or IP
// address and its "Zone name" field (outputRename, "Unnamed").
SheetDialog {
    id: root
    property string zoneId
    readonly property var zone: (Roon.zones || []).find(z => z.id === zoneId) || ({})
    readonly property var outs: zone.outputs || []
    function openFor(id) { zoneId = id; open(); }

    title: "Zone info"
    preferredWidth: Kirigami.Units.gridUnit * 22
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.Close

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        Kirigami.FormLayout {
            visible: root.outs.length > 1
            Layout.fillWidth: true
            Controls.TextField {
                Kirigami.FormData.label: "Grouped zone name:"
                Layout.fillWidth: true
                text: root.zone.name || ""
                placeholderText: root.outs.map(o => o.name || "Unnamed").join(" + ")
                onAccepted: Roon.renameAudioZone(String(root.zone.zoneOid || ""), text.trim())
            }
        }
        Kirigami.Heading { level: 5; text: "Zones" }
        Repeater {
            model: root.outs
            delegate: ColumnLayout {
                id: epd
                required property var modelData
                Layout.fillWidth: true
                spacing: 0
                opacity: modelData.available === false ? 0.6 : 1
                Controls.Label { Layout.fillWidth: true; visible: text !== ""; text: epd.modelData.typeText || ""; font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor }
                Controls.Label { Layout.fillWidth: true; visible: text !== ""; text: epd.modelData.device || ""; font.weight: Font.DemiBold; elide: Text.ElideRight }
                Controls.Label { Layout.fillWidth: true; visible: text !== ""; text: epd.modelData.deviceInfo || ""; font: Ui.smallFont; elide: Text.ElideRight }
                Kirigami.FormLayout {
                    Layout.fillWidth: true
                    Controls.TextField {
                        Kirigami.FormData.label: "Zone name:"
                        Layout.fillWidth: true
                        placeholderText: "Unnamed"
                        text: epd.modelData.endpointName !== undefined ? epd.modelData.endpointName : (epd.modelData.name || "")
                        onAccepted: Roon.muse("outputRename", { output: epd.modelData.id, name: text.trim() })
                    }
                }
            }
        }
    }
}
