import QtQuick
import Loom
import qs.DCommon.Common

// Roon's "Roon OS Devices" (dialog_configure_roonos, ZN-120): opened from Settings > Setup ("Find Roon OS") and from the Core
// chooser ("Configure Roon OS devices"). begin() asks loomd to scan (roonOsScan, 10 s); prop roonOs {searching, items [{ip, url,
// version, vendor, model, serial}]}; a row opens the device's web page.
LoomDialog {
    id: root
    readonly property var ro: Roon.roonOs || ({})
    function begin() { Roon.muse("roonOsScan"); open(); }
    heading: "Roon OS Devices"
    bodySpacing: 2
    LoadingState { compact: true; visible: !!root.ro.searching || (root.ro.items || []).length === 0; width: parent.width; text: "Searching for Roon OS Server…" }
    LineText { visible: (root.ro.items || []).length === 0; width: parent.width; text: "Make sure your Nucleus or Roon OS Server is turned on and connected to your network."; color: Style.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
    Repeater {
        model: root.ro.items || []
        delegate: ListRow {
            required property var modelData
            required property int index
            width: root.availableWidth
            height: osCol.implicitHeight + Style.spacingM * 2
            first: index === 0
            last: index === (root.ro.items || []).length - 1
            onClicked: Ui.openWebLink(modelData.url)
            Column {
                id: osCol
                anchors.left: parent.left; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                LineText { width: parent.width; text: [modelData.vendor, modelData.model].filter(x => !!x).join(" ") || "Roon OS"; font.pixelSize: Style.fontSizeLarge }
                LineText { width: parent.width; text: modelData.ip || ""; color: Style.primary }
                LineText { width: parent.width; visible: !!modelData.version; text: "Version: " + (modelData.version || ""); color: Style.onSurfaceVariant }
                LineText { width: parent.width; visible: !!modelData.serial; text: "Serial: " + (modelData.serial || ""); color: Style.onSurfaceVariant }
            }
        }
    }
    buttons: [ LoomButton { variant: "filled"; text: "Done"; onClicked: root.close() } ]
}
