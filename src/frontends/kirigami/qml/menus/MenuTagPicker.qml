import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's Manage Tags for a ⋯ menu's item (or, target "genre", the open genre page): every tag with
// a check for the ones it has (smart tags fill themselves, so they're read-only), plus a new tag.
SheetDialog {
    id: root
    property string target: "album"
    property string kind: ""      // "" = the open album / target page
    property string oid: ""

    function openFor(target, kind, oid, selection) {
        root.target = target || "album";
        root.kind = kind || "";
        root.oid = oid || "";
        newTag.text = "";
        if (selection)
            Roon.muse("loadTagsFor", Object.assign({ kind: root.kind }, selection));
        else if (root.kind)
            Roon.loadTagsFor(root.kind, root.oid);
        else if (root.target && root.target !== "album")
            Roon.loadTagsFor(root.target, "");
        else
            Roon.loadTags();
        open();
    }
    // The queue's own menu: tag every track of a scope (previous | upcoming | all); a tag some of them have shows partly checked.
    function openForQueue(scope) {
        root.target = "queue";
        root.kind = "queueAll";
        root.oid = "";
        newTag.text = "";
        Roon.loadTagsForQueue(scope);
        open();
    }
    function create() {
        const n = newTag.text.trim();
        if (n === "")
            return;
        Roon.createTagForAlbum(n);
        newTag.text = "";
    }

    title: "Tags"
    preferredWidth: Kirigami.Units.gridUnit * 22
    preferredHeight: Kirigami.Units.gridUnit * 26
    padding: 0
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: [
        Kirigami.Action { text: "Done"; icon.name: "dialog-ok"; onTriggered: root.close() }
    ]

    ColumnLayout {
        spacing: 0
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            spacing: Kirigami.Units.smallSpacing
            visible: root.kind !== "queueAll"
            Controls.TextField {
                id: newTag
                Layout.fillWidth: true
                placeholderText: "New tag"
                onAccepted: root.create()
            }
            Controls.Button {
                text: "Create and add"
                icon.name: "list-add"
                highlighted: true
                enabled: newTag.text.trim() !== ""
                onClicked: root.create()
            }
        }
        Kirigami.Separator { Layout.fillWidth: true; visible: root.kind !== "queueAll" }
        Repeater {
            model: Roon.tags || []
            delegate: Controls.ItemDelegate {
                id: tg
                required property var modelData
                readonly property bool smart: modelData.editable === false
                Layout.fillWidth: true
                enabled: !smart
                onClicked: Roon.tagTarget(modelData.oid || "", !modelData.checked)
                contentItem: RowLayout {
                    spacing: Kirigami.Units.largeSpacing
                    Controls.CheckBox {
                        tristate: true
                        checkState: tg.modelData.checked ? Qt.Checked : tg.modelData.partial ? Qt.PartiallyChecked : Qt.Unchecked
                        checkable: false
                        enabled: !tg.smart
                        focusPolicy: Qt.NoFocus
                        onClicked: Roon.tagTarget(tg.modelData.oid || "", !tg.modelData.checked)
                    }
                    Controls.Label {
                        Layout.fillWidth: true
                        text: (tg.modelData.name || "") + (tg.smart ? " · smart" : "")
                        elide: Text.ElideRight
                    }
                    Controls.Label {
                        visible: tg.modelData.count !== undefined && tg.modelData.count !== ""
                        text: tg.modelData.count !== undefined ? String(tg.modelData.count) : ""
                        color: Kirigami.Theme.disabledTextColor
                    }
                }
            }
        }
        Controls.Label {
            visible: (Roon.tags || []).length === 0
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            color: Kirigami.Theme.disabledTextColor
            text: "No tags yet. Name one above."
        }
    }
}
