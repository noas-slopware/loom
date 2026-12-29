import QtQuick
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common

// Roon's merge dialog (dialog_merge_performers / dialog_merge_works, docs/ipc-protocol.md "Merge"): the artists, composers or
// compositions picked in the browser, "Select a primary ...", and a click on a row is the choice (mergeCommit {primary}); the
// others' content is redirected to it. loomd answers `mergeInfo`; after the merge it becomes {merged: true|false}.
LoomDialog {
    id: root
    readonly property var info: Roon.mergeInfo || ({})
    readonly property bool works: info.kind === "work"
    readonly property var items: info.items || []
    heading: info.title || "Merge"
    dialogWidth: 520
    // Set once the answer for this opening is in (the prop still holds the last merge's result until then).
    property bool sawInfo: false
    function begin(kind, selection) {
        sawInfo = false;
        Roon.muse("mergeLoad", Object.assign({ kind: kind }, selection));
        open();
    }
    onInfoChanged: {
        if (!visible) return;
        if (info.title !== undefined) sawInfo = true;
        if (sawInfo && info.merged !== undefined) {
            const ok = !!info.merged;
            close();
            Ui.mergeFinished(ok);
            snack(ok ? "Merged." : "Your Roon Server couldn't merge them.");
        }
    }
    signal toast(string text)
    function snack(t) { root.toast(t); }
    onClosed: Roon.muse("mergeClear", {})

    LineText {
        width: parent.width
        text: root.info.prompt || ""
        font.pixelSize: Style.fontSizeLarge
        font.weight: Style.fontWeightMedium
        visible: text !== ""
    }
    LineText {
        width: parent.width
        visible: text !== ""
        text: root.info.text || ""
        color: Style.onSurfaceVariant
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
    }
    LoadingState { compact: true; visible: !!root.info.loading || !!root.info.saving; width: parent.width; text: root.info.saving ? "Saving…" : "Loading…" }
    Column {
        id: list
        visible: !root.info.loading
        width: parent.width
        spacing: 2
        enabled: !root.info.saving
        opacity: enabled ? 1 : 0.5
        Repeater {
            model: root.items
            delegate: ListRow {
                id: row
                required property var modelData
                required property int index
                width: list.width
                height: root.works ? 88 : 72
                first: index === 0
                last: index === root.items.length - 1
                restColor: Style.chipSurfaceNested
                onClicked: Roon.muse("mergeCommit", { primary: String(row.modelData.oid) })
                CoverArt {
                    id: art
                    anchors.verticalCenter: parent.verticalCenter
                    width: root.works ? 56 : 48; height: width
                    imageKey: row.modelData.image || ""
                    circle: !root.works
                    radius: Style.cornerRadiusS
                    requestSize: 112
                    placeholderIcon: root.works ? "library_music" : "person"
                }
                Column {
                    anchors.left: art.right
                    anchors.leftMargin: Style.spacingL
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    LineText { width: parent.width; text: row.modelData.name || row.modelData.title || ""; font.pixelSize: Style.fontSizeLarge; font.weight: Style.fontWeightMedium }
                    // Artists and composers: their albums and compositions. Compositions: recordings, then Roon's labelled facts.
                    LineText { width: parent.width; visible: text !== ""; text: row.modelData.albums || row.modelData.recordings || ""; color: Style.onSurfaceVariant }
                    LineText { width: parent.width; visible: text !== ""; text: row.modelData.compositions || ""; color: Style.onSurfaceVariant }
                    LineText {
                        width: parent.width
                        visible: root.works && text !== ""
                        font.pixelSize: Style.fontSizeSmall
                        color: Style.onSurfaceVariant
                        text: [["Period", row.modelData.period], ["Date", row.modelData.dates], ["Form", row.modelData.form], ["For", row.modelData.instrumentation]]
                              .filter(p => !!p[1]).map(p => p[0] + ": " + p[1]).join(" · ")
                    }
                }
            }
        }
    }
    buttons: [ LoomButton { variant: "text"; text: "Cancel"; onClicked: root.close() } ]
}
