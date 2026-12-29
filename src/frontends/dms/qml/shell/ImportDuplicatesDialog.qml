import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's duplicate files dialog (win_import_dups, import.broo:295-410), from importStatus.duplicates:
// the files that already have a track in the library, a check box each (all ticked), the new file,
// the existing track and its source; "Import N duplicates" (importDuplicates {paths}) or Cancel
// (importDuplicatesDismiss).
LoomDialog {
    id: root
    readonly property var st: Roon.importStatus || ({})
    readonly property var dups: st.duplicates || []
    property var ticked: ({})
    // Plain JS strings: the call's args go out as JSON.
    readonly property var chosen: dups.filter(d => ticked[d.path] !== false).map(d => String(d.path))
    readonly property bool wanted: dups.length > 0
    onWantedChanged: if (wanted) { ticked = ({}); open(); } else close()
    Component.onCompleted: if (wanted) open()
    property bool answered: false
    onAboutToShow: answered = false
    onClosed: if (!answered && wanted) Roon.muse("importDuplicatesDismiss", {})
    closePolicy: Popup.CloseOnEscape
    heading: st.duplicatesTitle || "Import duplicates"
    dialogWidth: 720

    LineText { width: parent.width; text: root.st.duplicatesText || "Duplicate files were found while importing."; wrapMode: Text.WordWrap; elide: Text.ElideNone }
    LineText { width: parent.width; text: root.st.duplicatesHint || "Select which files you would like to import."; color: Style.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
    // Header row: Roon's three columns.
    Row {
        width: parent.width
        readonly property var cols: root.st.duplicatesColumns || ["New file name", "Existing track", "Source"]
        Item { width: 40; height: 1 }
        LineText { width: (parent.width - 40) * 0.42; text: parent.cols[0]; font.weight: Style.fontWeightMedium; color: Style.onSurfaceVariant; visible: !Ui.compact }
        LineText { width: (parent.width - 40) * 0.38; text: parent.cols[1]; font.weight: Style.fontWeightMedium; color: Style.onSurfaceVariant; visible: !Ui.compact }
        LineText { width: (parent.width - 40) * 0.2; text: parent.cols[2]; font.weight: Style.fontWeightMedium; color: Style.onSurfaceVariant; visible: !Ui.compact }
    }
    Column {
        width: parent.width
        spacing: 2
        Repeater {
            model: root.dups
            delegate: ListRow {
                id: dr
                required property var modelData
                required property int index
                readonly property var t: modelData.existingTrack || ({})
                readonly property bool on: root.ticked[modelData.path] !== false
                width: parent.width
                height: Ui.compact ? 88 : 64
                first: index === 0
                last: index === root.dups.length - 1
                onClicked: { const t = Object.assign({}, root.ticked); t[modelData.path] = !dr.on; root.ticked = t; }
                DIcon { id: box; size: Style.iconSize; anchors.verticalCenter: parent.verticalCenter; name: dr.on ? "check_box" : "check_box_outline_blank"; filled: dr.on; color: dr.on ? Style.primary : Style.onSurfaceVariant }
                Flow {
                    anchors.left: box.right; anchors.leftMargin: Style.spacingM
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    readonly property real w: width
                    Column {
                        width: Ui.compact ? parent.w : parent.w * 0.42
                        LineText { width: parent.width; text: dr.modelData.fileName || ""; font.weight: Style.fontWeightMedium }
                        LineText { width: parent.width; text: dr.modelData.directory || ""; font.pixelSize: Style.fontSizeSmall; color: Style.onSurfaceVariant }
                    }
                    Column {
                        width: Ui.compact ? parent.w * 0.7 : parent.w * 0.38
                        LineText { width: parent.width; text: dr.t.title || ""; }
                        LineText { width: parent.width; text: dr.t.artist || dr.t.subtitle || ""; font.pixelSize: Style.fontSizeSmall; color: Style.onSurfaceVariant }
                    }
                    LineText { width: Ui.compact ? parent.w * 0.3 : parent.w * 0.2; text: dr.t.contentSource || ""; color: Style.onSurfaceVariant }
                }
            }
        }
    }
    buttons: [
        LoomButton { variant: "text"; text: "Cancel"; onClicked: { root.answered = true; Roon.muse("importDuplicatesDismiss", {}); root.close(); } },
        LoomButton {
            variant: "filled"
            enabled: root.chosen.length > 0
            text: root.chosen.length === 1 ? "Import 1 duplicate" : "Import " + root.chosen.length + " duplicates"
            onClicked: { root.answered = true; Roon.muse("importDuplicates", { paths: JSON.parse(JSON.stringify(root.chosen)) }); root.close(); }
        }
    ]
}
