import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.formcard as FormCard
import LoomKirigami

// Roon's convolution filter: the current filter ("(none)" when empty), "Load convolution filter"
// (a file chooser limited to the extensions the Core takes) and Clear. A filter the Core refuses
// comes back in Roon.dspUploadResult and is listed in "Error loading convolution filter".
FormCard.FormCard {
    maximumWidth: Kirigami.Units.gridUnit * 80
    id: root
    property var item: ({})
    readonly property var result: Roon.dspUploadResult || ({})
    readonly property var errors: result.errors || []
    readonly property var exts: item.extensions || []
    property bool asked: false

    FormCard.FormTextDelegate {
        text: "Currently selected filter"
        description: root.item.filterName || "(none)"
    }
    FormCard.FormDelegateSeparator {}
    FormCard.FormButtonDelegate {
        text: "Load convolution filter"
        description: root.exts.length ? "Accepted: " + root.exts.map(e => "." + e).join(", ") : ""
        icon.name: "document-open"
        onClicked: picker.open()
    }
    FormCard.FormDelegateSeparator { visible: !!root.item.filterName }
    FormCard.FormButtonDelegate {
        visible: !!root.item.filterName
        text: "Clear"
        icon.name: "edit-clear"
        onClicked: Roon.muse("dspConvolutionClear", { oid: root.item.subOid })
    }

    FileDialog {
        id: picker
        title: "Load convolution filter"
        fileMode: FileDialog.OpenFile
        nameFilters: [root.exts.length ? "Convolution filters (" + root.exts.map(e => "*." + e).join(" ") + ")" : "All files (*)", "All files (*)"]
        onAccepted: {
            root.asked = true;
            Roon.muse("dspConvolutionUpload", { oid: root.item.subOid, path: selectedFile.toString().replace(/^file:\/\//, "") });
        }
    }

    // The same prop re-emits on every upload; only a refusal asked for here opens the list.
    onResultChanged: if (asked && result.ok === false && errors.length > 0) { asked = false; errorDialog.open(); }
    function shotErrors() { errorDialog.open(); }
    SheetDialog {
        id: errorDialog
        title: "Error loading convolution filter"
        preferredWidth: Kirigami.Units.gridUnit * 28
        padding: 0
        standardButtons: Kirigami.Dialog.Close
        ColumnLayout {
            spacing: 0
            Repeater {
                model: root.errors
                delegate: Controls.ItemDelegate {
                    required property var modelData
                    Layout.fillWidth: true
                    hoverEnabled: false
                    down: false
                    contentItem: ColumnLayout {
                        spacing: 0
                        Controls.Label {
                            Layout.fillWidth: true
                            text: (modelData.file || "") + (modelData.line ? ", line " + modelData.line : "")
                            font.weight: Font.DemiBold
                            wrapMode: Text.Wrap
                        }
                        Controls.Label {
                            Layout.fillWidth: true
                            // Roon's sentence for the error key (loomd fills `text`; the raw key is the fallback)
                            text: modelData.text || ((modelData.error || "") + (modelData.value ? ": " + modelData.value : ""))
                            wrapMode: Text.Wrap
                            color: Kirigami.Theme.negativeTextColor
                        }
                    }
                }
            }
        }
    }
}
