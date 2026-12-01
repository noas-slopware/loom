import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's duplicate files dialog (win_import_dups, import.broo:295-410), from importStatus.duplicates:
// the files that already have a track in the library, a check box each (all ticked), the new file,
// the existing track and its source; "Import N duplicates" (importDuplicates {paths}) or Cancel
// (importDuplicatesDismiss).
DDialog {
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

    StyledText { width: parent.width; text: root.st.duplicatesText || "Duplicate files were found while importing."; wrapMode: Text.WordWrap; elide: Text.ElideNone }
    StyledText { width: parent.width; text: root.st.duplicatesHint || "Select which files you would like to import."; color: Theme.onSurfaceVariant; wrapMode: Text.WordWrap; elide: Text.ElideNone }
    // Header row: Roon's three columns.
    Row {
        width: parent.width
        readonly property var cols: root.st.duplicatesColumns || ["New file name", "Existing track", "Source"]
        Item { width: 40; height: 1 }
        StyledText { width: (parent.width - 40) * 0.42; text: parent.cols[0]; font.weight: Ui.fontWeightMedium; color: Theme.onSurfaceVariant; visible: !Ui.compact }
        StyledText { width: (parent.width - 40) * 0.38; text: parent.cols[1]; font.weight: Ui.fontWeightMedium; color: Theme.onSurfaceVariant; visible: !Ui.compact }
        StyledText { width: (parent.width - 40) * 0.2; text: parent.cols[2]; font.weight: Ui.fontWeightMedium; color: Theme.onSurfaceVariant; visible: !Ui.compact }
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
                DIcon { id: box; anchors.verticalCenter: parent.verticalCenter; name: dr.on ? "check_box" : "check_box_outline_blank"; filled: dr.on; color: dr.on ? Theme.primary : Theme.onSurfaceVariant }
                Flow {
                    anchors.left: box.right; anchors.leftMargin: Ui.spacingM
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    readonly property real w: width
                    Column {
                        width: Ui.compact ? parent.w : parent.w * 0.42
                        StyledText { width: parent.width; text: dr.modelData.fileName || ""; font.weight: Ui.fontWeightMedium }
                        StyledText { width: parent.width; text: dr.modelData.directory || ""; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
                    }
                    Column {
                        width: Ui.compact ? parent.w * 0.7 : parent.w * 0.38
                        StyledText { width: parent.width; text: dr.t.title || ""; }
                        StyledText { width: parent.width; text: dr.t.artist || dr.t.subtitle || ""; font.pixelSize: Ui.fontSizeSmall; color: Theme.onSurfaceVariant }
                    }
                    StyledText { width: Ui.compact ? parent.w * 0.3 : parent.w * 0.2; text: dr.t.contentSource || ""; color: Theme.onSurfaceVariant }
                }
            }
        }
    }
    buttons: [
        DButton { variant: "text"; text: "Cancel"; onClicked: { root.answered = true; Roon.muse("importDuplicatesDismiss", {}); root.close(); } },
        DButton {
            variant: "filled"
            enabled: root.chosen.length > 0
            text: root.chosen.length === 1 ? "Import 1 duplicate" : "Import " + root.chosen.length + " duplicates"
            onClicked: { root.answered = true; Roon.muse("importDuplicates", { paths: JSON.parse(JSON.stringify(root.chosen)) }); root.close(); }
        }
    ]
}
