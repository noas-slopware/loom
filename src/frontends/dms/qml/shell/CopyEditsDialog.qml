import QtQuick
import Loom
import qs.DCommon.Common
import qs.DCommon.Widgets

// "Copy edits to another version": the open album's edits onto another version of it in the library. The Core's answer
// (what it copied, or why it could not) takes the place of the choice.
LoomDialog {
    id: root
    property var from: ({})
    property var versions: []
    property string picked: ""
    property bool busy: false
    property string result: ""
    property bool failed: false
    heading: "Copy edits to another version"
    dialogWidth: 520
    function begin(album, rows) {
        from = { oid: album.oid || "", title: album.title || "" };
        versions = rows.filter(v => !v.current);
        picked = versions.length === 1 ? versions[0].oid : "";
        busy = false; result = ""; failed = false;
        open();
    }
    function copy() {
        if (!picked || busy) return;
        busy = true; result = "";
        answer.arm();
        Roon.muse("albumCopyEdits", { from: from.oid, to: picked });
    }
    onClosed: answer.disarm()
    CallResultWatcher {
        id: answer
        call: "albumCopyEdits"
        onGot: (ok, text) => { root.busy = false; root.failed = !ok; root.result = text; }
    }
    LineText {
        width: parent.width
        text: "Choose the version to copy this version's edits to. Title, artist, original release and recording dates, performers, credits, genres, tags and flags are copied. Edits the other version already has are kept. The version name, its release date, label, catalogue number, images and track edits are not copied."
        color: Style.onSurfaceVariant
        wrapMode: Text.WordWrap; elide: Text.ElideNone
    }
    Column {
        width: parent.width
        spacing: 2
        Repeater {
            model: root.versions
            delegate: ListRow {
                id: row
                required property var modelData
                required property int index
                readonly property var v: modelData
                width: parent.width; height: 64
                first: index === 0; last: index === root.versions.length - 1
                selected: root.picked === v.oid
                enabled: !root.busy
                Accessible.role: Accessible.RadioButton
                Accessible.checked: selected
                onClicked: { root.picked = v.oid; root.result = ""; }
                CoverArt { id: cov; width: 44; height: 44; anchors.verticalCenter: parent.verticalCenter; imageKey: row.v.image || ""; requestSize: 120; radius: Style.cornerRadiusS }
                Column {
                    anchors.left: cov.right; anchors.leftMargin: Style.spacingM
                    anchors.right: mark.left; anchors.rightMargin: Style.spacingS
                    anchors.verticalCenter: parent.verticalCenter
                    LineText { width: parent.width; text: row.v.title || ""; font.weight: Style.fontWeightMedium }
                    LineText {
                        width: parent.width
                        text: [row.v.tracks ? row.v.tracks + (row.v.tracks === 1 ? " track" : " tracks") : "", row.v.formatText || row.v.format || ""].concat(row.v.storageLocations || []).filter(x => !!x).join(" · ")
                        color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall
                    }
                }
                DIcon { id: mark; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; name: row.selected ? "radio_button_checked" : "radio_button_unchecked"; color: row.selected ? Style.primary : Style.onSurfaceVariant }
            }
        }
    }
    LineText {
        visible: root.result !== ""
        width: parent.width
        text: root.result
        color: root.failed ? Style.error : Style.onSurface
        wrapMode: Text.WordWrap; elide: Text.ElideNone
    }
    buttons: [
        LoomButton { variant: "text"; text: "Close"; onClicked: root.close() },
        LoomButton { variant: "filled"; text: root.busy ? "Copying..." : "Copy edits"; enabled: root.picked !== "" && !root.busy; onClicked: root.copy() }
    ]
}
