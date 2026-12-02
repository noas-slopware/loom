import QtQuick
import Loom

// Roon's "Roon OS Devices" (dialog_configure_roonos, ZN-120): opened from Settings > Setup ("Find Roon OS") and from the Core
// chooser ("Configure Roon OS devices"). begin() asks loomd to scan (roonOsScan, 10 s); prop roonOs {searching, items [{ip, url,
// version, vendor, model, serial}]}; a row opens the device's web page.
DDialog {
    id: root
    readonly property var ro: Roon.roonOs || ({})
    function begin() { Roon.muse("roonOsScan"); open(); }
    heading: "Roon OS Devices"
    bodySpacing: 2
    StyledText { visible: !!root.ro.searching || (root.ro.items || []).length === 0; width: parent.width; text: "Searching for Roon OS Server..."; font.weight: Ui.fontWeightMedium }
    StyledText { visible: (root.ro.items || []).length === 0; width: parent.width; text: "Make sure your Nucleus or Roon OS Server is turned on and connected to your network."; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
    Repeater {
        model: root.ro.items || []
        delegate: ListRow {
            required property var modelData
            required property int index
            width: root.availableWidth
            height: osCol.implicitHeight + Ui.spacingM * 2
            first: index === 0
            last: index === (root.ro.items || []).length - 1
            onClicked: Ui.openWebLink(modelData.url)
            Column {
                id: osCol
                anchors.left: parent.left; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                StyledText { width: parent.width; text: [modelData.vendor, modelData.model].filter(x => !!x).join(" ") || "Roon OS"; font.pixelSize: Ui.fontSizeLarge }
                StyledText { width: parent.width; text: modelData.ip || ""; color: Theme.primary }
                StyledText { width: parent.width; visible: !!modelData.version; text: "Version: " + (modelData.version || ""); color: Theme.onSurfaceVariant }
                StyledText { width: parent.width; visible: !!modelData.serial; text: "Serial: " + (modelData.serial || ""); color: Theme.onSurfaceVariant }
            }
        }
    }
    LinkText { text: "More about Roon OS"; color: Theme.primary; topPadding: Ui.spacingS; onActivated: Ui.openWebLink("https://go.roonlabs.com/Roon/RoonOSInfo") }
    buttons: [ DButton { variant: "filled"; text: "Done"; onClicked: root.close() } ]
}
