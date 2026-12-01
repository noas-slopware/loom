import QtQuick
import QtQuick.Dialogs
import Loom

// Roon's convolution editor: the filter in use ("(none)" without one), "Load convolution
// filter" (a file chooser limited to the extensions Roon takes) and Clear. A load that Roon
// refuses comes back in dspUploadResult.errors, shown as file, line and what is wrong.
Column {
    id: root
    property var item
    readonly property var errors: (Roon.dspUploadResult && Roon.dspUploadResult.errors) || []
    function localPath(url) {
        let p = url.toString();
        if (p.startsWith("file://"))
            p = decodeURIComponent(p.substring(7));
        return p;
    }
    function pick() { chooser.open(); }
    spacing: Ui.spacingM

    ListRow {
        width: root.width
        // Compact windows put the buttons under the filter name.
        height: Ui.compact ? convText.implicitHeight + btns.height + Ui.spacingM * 2 + Ui.spacingS : 72
        interactive: false
        first: true
        last: true
        restColor: Theme.surfaceContainerLow
        Column {
            id: convText
            x: 0
            width: Ui.compact ? parent.width : parent.width - btns.width - Ui.spacingL
            y: Ui.compact ? Ui.spacingM : (parent.height - height) / 2
            StyledText { width: parent.width; text: "Currently selected filter"; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
            StyledText { width: parent.width; text: root.item && root.item.filterName ? root.item.filterName : "(none)"; font.pixelSize: Ui.fontSizeLarge }
        }
        Row {
            id: btns
            x: Ui.compact ? 0 : parent.width - width
            y: Ui.compact ? convText.y + convText.height + Ui.spacingS : (parent.height - height) / 2
            spacing: Ui.spacingS
            DButton { variant: "tonal"; iconName: "upload_file"; text: "Load convolution filter"; buttonHeight: Ui.buttonHeightXS; anchors.verticalCenter: parent.verticalCenter; onClicked: root.pick() }
            DButton {
                variant: "outlined"
                iconName: "close"
                text: "Clear"
                buttonHeight: Ui.buttonHeightXS
                enabled: !!(root.item && root.item.filterName)
                anchors.verticalCenter: parent.verticalCenter
                onClicked: Roon.muse("dspConvolutionClear", { oid: root.item.subOid })
            }
        }
    }
    Rectangle {
        visible: root.errors.length > 0
        width: root.width
        height: errCol.implicitHeight + Ui.spacingL * 2
        radius: Theme.radius("l")
        color: Theme.errorContainer
        Column {
            id: errCol
            anchors.fill: parent
            anchors.margins: Ui.spacingL
            spacing: Ui.spacingS
            StyledText { text: "Error loading convolution filter"; font.weight: Ui.fontWeightMedium; color: Theme.onErrorContainer }
            Repeater {
                model: root.errors
                delegate: StyledText {
                    required property var modelData
                    width: errCol.width
                    text: (modelData.file || "") + (modelData.line !== undefined && modelData.line !== null ? ":" + modelData.line : "") + "  " + (modelData.error || "") + (modelData.value ? " (" + modelData.value + ")" : "")
                    color: Theme.onErrorContainer
                    font.pixelSize: Ui.fontSizeSmall
                    wrapMode: Text.WrapAnywhere
                    elide: Text.ElideNone
                }
            }
        }
    }
    FileDialog {
        id: chooser
        title: "Load convolution filter"
        fileMode: FileDialog.OpenFile
        nameFilters: ["Convolution filters (" + ((root.item && root.item.extensions) || []).map(e => "*." + e).join(" ") + ")"]
        onAccepted: Roon.muse("dspConvolutionUpload", { oid: root.item.subOid, path: root.localPath(selectedFile) })
    }
}
