import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's menu_loudness_info: "Dynamic range", what it means, and a "More info" link to Roon's knowledge base.
SheetDialog {
    id: root
    title: "Dynamic range"
    preferredWidth: Kirigami.Units.gridUnit * 24
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [ Kirigami.Action { text: "Close"; icon.name: "dialog-close"; onTriggered: root.close() } ]
    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        Controls.Label {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            text: "Dynamic range measures the difference in volume between the softest and the loudest portions of a track or album. It is most useful when comparing different releases of the same material."
            wrapMode: Text.Wrap
        }
        Controls.Button {
            Layout.leftMargin: Kirigami.Units.largeSpacing
            Layout.bottomMargin: Kirigami.Units.largeSpacing
            flat: true
            text: "More info"
            icon.name: "help-about"
            onClicked: Qt.openUrlExternally("http://go.roonlabs.com/Roon/kbdynamicrange")
        }
    }
}
