import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's "Choose a zone" (dialog_audio_device_picker): the zone menu's "Device setup" on a zone with several endpoints
// asks which one first. A filter field, then each endpoint with its product line art, name ("Unnamed") and the audio
// device's name; picking one emits chosen(endpoint oid).
SheetDialog {
    id: root
    signal chosen(string endpointOid)
    readonly property var endpoints: (Roon.zoneSetup && Roon.zoneSetup.endpoints) || []
    readonly property var outputs: Roon.currentZone.outputs || []
    property string filter: ""
    function deviceLine(ep) {
        const o = outputs.find(x => String(x.endpointOid || "") === String(ep.oid)) || {};
        return o.device || (ep.product && ep.product.name) || "";
    }
    onAboutToShow: { filter = ""; filterField.text = ""; }

    title: "Choose a zone"
    preferredWidth: Kirigami.Units.gridUnit * 22
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.Cancel

    ColumnLayout {
        spacing: Kirigami.Units.smallSpacing
        Kirigami.SearchField {
            id: filterField
            Layout.fillWidth: true
            onTextChanged: root.filter = text.trim().toLowerCase()
        }
        Repeater {
            model: root.endpoints.filter(e => root.filter === "" || String(e.name || "").toLowerCase().indexOf(root.filter) >= 0
                                              || root.deviceLine(e).toLowerCase().indexOf(root.filter) >= 0)
            delegate: Controls.ItemDelegate {
                id: row
                required property var modelData
                Layout.fillWidth: true
                onClicked: { root.chosen(String(modelData.oid)); root.close(); }
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    Item {
                        Layout.preferredWidth: Kirigami.Units.iconSizes.large
                        Layout.preferredHeight: Kirigami.Units.iconSizes.large
                        Image {
                            id: art
                            anchors.fill: parent
                            fillMode: Image.PreserveAspectFit
                            source: row.modelData.product && row.modelData.product.lineArt ? Roon.artUrl(row.modelData.product.lineArt, 96) : ""
                            asynchronous: true
                            visible: status === Image.Ready
                        }
                        Kirigami.Icon { anchors.fill: parent; visible: !art.visible; source: "audio-speakers" }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Controls.Label { Layout.fillWidth: true; text: row.modelData.name || "Unnamed"; font.weight: Font.DemiBold; elide: Text.ElideRight }
                        Controls.Label { Layout.fillWidth: true; visible: text !== ""; text: root.deviceLine(row.modelData); font: Ui.smallFont; color: Kirigami.Theme.disabledTextColor; elide: Text.ElideRight }
                    }
                }
            }
        }
    }
}
