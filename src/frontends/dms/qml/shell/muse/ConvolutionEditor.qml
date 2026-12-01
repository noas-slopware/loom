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
    // Roon's dialog_convolution_parse_errors: one row per error, "<file>, line <n>" and Roon's sentence for it.
    function showErrors() { if (root.errors.length > 0) errDialog.open(); }
    Component.onCompleted: showErrors()
    Connections { target: Roon; function onDspUploadResultChanged() { root.showErrors(); } }
    DDialog {
        id: errDialog
        heading: "Error loading convolution filter"
        bodySpacing: 2
        Repeater {
            model: root.errors
            delegate: ListRow {
                id: er
                required property var modelData
                required property int index
                width: errDialog.availableWidth
                height: erCol.implicitHeight + Ui.spacingM * 2
                interactive: false
                first: index === 0
                last: index === root.errors.length - 1
                restColor: Theme.surfaceContainerLow
                Column {
                    id: erCol
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    StyledText {
                        visible: text !== ""
                        width: parent.width
                        text: (er.modelData.file || "") + (er.modelData.line !== undefined && er.modelData.line !== null && er.modelData.line > 0 ? ", line " + er.modelData.line : "")
                        color: Theme.onSurfaceVariant
                        font.pixelSize: Ui.fontSizeSmall
                        wrapMode: Text.WrapAnywhere
                        elide: Text.ElideNone
                    }
                    StyledText {
                        width: parent.width
                        text: er.modelData.text || ((er.modelData.error ? "Unknown " + er.modelData.error : "Unexpected error"))
                        color: Theme.error
                        wrapMode: Text.WordWrap
                        elide: Text.ElideNone
                    }
                }
            }
        }
        buttons: [ DButton { variant: "text"; text: "Close"; onClicked: errDialog.close() } ]
    }
    FileDialog {
        id: chooser
        title: "Load convolution filter"
        fileMode: FileDialog.OpenFile
        nameFilters: ["Convolution filters (" + ((root.item && root.item.extensions) || []).map(e => "*." + e).join(" ") + ")"]
        onAccepted: Roon.muse("dspConvolutionUpload", { oid: root.item.subOid, path: root.localPath(selectedFile) })
    }
}
