import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// Roon's update mode popup (popup_device_update, from the gear on an update row): three radio rows, "Automatically install all
// updates" (AutoAlways), "Automatically install bugfix and other minor updates" (AutoCompatible), "Ask before downloading any
// updates" (AskAlways). `picked(mode)` is a click on a row; the host sends coreSetUpdateMode {mode} for the Server or
// roonBridgeUpdate {uniqueId, action: "setUpdateMode", mode} for a Bridge.
SheetDialog {
    id: root
    property string mode: ""
    signal picked(string mode)
    readonly property var modes: [
        { value: "AutoAlways", text: "Automatically install all updates" },
        { value: "AutoCompatible", text: "Automatically install bugfix and other minor updates" },
        { value: "AskAlways", text: "Ask before downloading any updates" }
    ]
    title: "Software updates"
    preferredWidth: Kirigami.Units.gridUnit * 26
    padding: 0
    formContent: true
    standardButtons: Kirigami.Dialog.Close

    ColumnLayout {
        spacing: 0
        FormCard.FormCard {
            Layout.fillWidth: true
            Layout.preferredWidth: Kirigami.Units.gridUnit * 26
            maximumWidth: Kirigami.Units.gridUnit * 80
            Repeater {
                model: root.modes
                delegate: FormCard.FormRadioDelegate {
                    id: rd
                    required property var modelData
                    text: modelData.text
                    onToggled: { root.mode = modelData.value; root.picked(modelData.value); }
                    Binding { target: rd; property: "checked"; value: root.mode === rd.modelData.value }
                }
            }
        }
    }
}
