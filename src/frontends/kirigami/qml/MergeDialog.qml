import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's merge dialog (dialog_merge_performers / dialog_merge_works): "Merge artists" with "Select a primary artist" and
// one row per item with its counts; clicking a row is the choice (mergeCommit {primary}). mergeInfo is what loomd read
// back from the Core. Closing the dialog is mergeClear.
SheetDialog {
    id: root
    readonly property var info: Roon.mergeInfo || ({})
    readonly property var items: info.items || []
    readonly property bool busy: !!info.loading || !!info.saving
    readonly property bool compositions: info.kind === "work"
    property bool asked: false

    function openFor(kind, selection) {
        asked = true;
        Roon.muse("mergeLoad", Object.assign({ kind: kind }, selection));
        open();
    }
    function choose(oid) { Roon.muse("mergeCommit", { primary: String(oid) }); }

    title: info.title || "Merge"
    preferredWidth: Kirigami.Units.gridUnit * 28
    padding: 0
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [ Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; enabled: !root.info.saving; onTriggered: root.close() } ]
    onClosed: { asked = false; Roon.muse("mergeClear", {}); }
    // A finished merge (true) closes the dialog; a refused one (false) leaves the choice open.
    Connections {
        target: Roon
        function onMergeInfoChanged() {
            if (root.asked && root.visible && Roon.mergeInfo.merged === true)
                root.close();
        }
    }

    ColumnLayout {
        spacing: 0
        Controls.Label {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            visible: !root.busy || root.items.length > 0
            text: root.info.prompt || ""
            font.weight: Font.DemiBold
            wrapMode: Text.Wrap
        }
        Controls.Label {
            Layout.fillWidth: true
            Layout.leftMargin: Kirigami.Units.largeSpacing
            Layout.rightMargin: Kirigami.Units.largeSpacing
            Layout.bottomMargin: Kirigami.Units.largeSpacing
            visible: text !== ""
            text: root.info.text || ""
            wrapMode: Text.Wrap
            color: Kirigami.Theme.disabledTextColor
            font: Ui.smallFont
        }
        Kirigami.Separator { Layout.fillWidth: true }
        Controls.BusyIndicator {
            Layout.alignment: Qt.AlignHCenter
            Layout.margins: Kirigami.Units.largeSpacing
            visible: root.busy
            running: visible
        }
        Controls.Label {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            visible: root.info.merged === false
            text: "Roon couldn't merge these."
            color: Kirigami.Theme.negativeTextColor
        }
        Repeater {
            model: root.items
            delegate: Controls.ItemDelegate {
                id: row
                required property var modelData
                readonly property var lines: root.compositions
                    ? [modelData.recordings, modelData.period ? "Period: " + modelData.period : "", modelData.dates ? "Date: " + modelData.dates : "",
                       modelData.form ? "Form: " + modelData.form : "", modelData.instrumentation ? "For: " + modelData.instrumentation : ""].filter(t => !!t)
                    : [modelData.albums, modelData.compositions].filter(t => !!t)
                Layout.fillWidth: true
                enabled: !root.busy
                onClicked: root.choose(modelData.oid)
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    Item {
                        Layout.preferredWidth: Kirigami.Units.iconSizes.large
                        Layout.preferredHeight: Kirigami.Units.iconSizes.large
                        PersonAvatar {
                            anchors.fill: parent
                            visible: !root.compositions
                            name: row.modelData.name || ""
                            imageKey: row.modelData.image || ""
                        }
                        CoverImage {
                            anchors.fill: parent
                            visible: root.compositions
                            imageKey: row.modelData.image || ""
                            requestSize: 120
                            fallbackIcon: "view-media-playlist"
                        }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Controls.Label {
                            Layout.fillWidth: true
                            text: row.modelData.name || row.modelData.title || ""
                            elide: Text.ElideRight
                            font.weight: Font.DemiBold
                        }
                        Repeater {
                            model: row.lines
                            delegate: Controls.Label {
                                required property string modelData
                                Layout.fillWidth: true
                                text: modelData
                                elide: Text.ElideRight
                                color: Kirigami.Theme.disabledTextColor
                                font: Ui.smallFont
                            }
                        }
                    }
                }
            }
        }
    }
}
