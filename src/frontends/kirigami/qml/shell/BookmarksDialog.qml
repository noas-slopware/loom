import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's bookmarks (DMS BookmarksDialog): "Add bookmark" (name it; Ctrl+B) and "Manage bookmarks"
// (rename in place, reorder, remove). The list itself lives in Main (saved as {name, page, args}).
Kirigami.Dialog {
    id: root
    property string mode: "add"          // add | manage
    property var bookmarks: []
    property string suggestedName: ""
    signal added(string name)
    signal changed(var list)

    title: mode === "add" ? "Add bookmark" : "Bookmarks"
    preferredWidth: Kirigami.Units.gridUnit * 24
    standardButtons: Kirigami.Dialog.NoButton
    customFooterActions: mode === "add" ? [cancelAction, saveAction] : [doneAction]
    readonly property Kirigami.Action cancelAction: Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: root.close() }
    readonly property Kirigami.Action saveAction: Kirigami.Action {
        text: "Save"
        icon.name: "bookmark-new"
        enabled: nameField.text.trim() !== ""
        onTriggered: { root.added(nameField.text.trim()); root.close(); }
    }
    readonly property Kirigami.Action doneAction: Kirigami.Action { text: "Done"; icon.name: "dialog-ok"; onTriggered: root.close() }
    onAboutToShow: nameField.text = suggestedName
    onOpened: if (mode === "add") { nameField.forceActiveFocus(); nameField.selectAll(); }

    function move(i, d) {
        const l = bookmarks.slice();
        const b = l.splice(i, 1)[0];
        l.splice(i + d, 0, b);
        changed(l);
    }

    ColumnLayout {
        spacing: 0
        Controls.TextField {
            id: nameField
            visible: root.mode === "add"
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            placeholderText: "Bookmark name"
            onAccepted: root.saveAction.trigger()
        }
        Controls.Label {
            visible: root.mode === "manage" && root.bookmarks.length === 0
            Layout.fillWidth: true
            Layout.margins: Kirigami.Units.largeSpacing
            text: "No bookmarks yet. Press Ctrl+B on any page to add one."
            wrapMode: Text.Wrap
            color: Kirigami.Theme.disabledTextColor
        }
        Repeater {
            model: root.mode === "manage" ? root.bookmarks : []
            delegate: RowLayout {
                id: row
                required property var modelData
                required property int index
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.largeSpacing
                Layout.rightMargin: Kirigami.Units.smallSpacing
                spacing: Kirigami.Units.smallSpacing
                Controls.TextField {
                    Layout.fillWidth: true
                    text: row.modelData.name
                    onEditingFinished: if (text.trim() !== "" && text.trim() !== row.modelData.name) {
                        const l = root.bookmarks.slice();
                        l[row.index] = Object.assign({}, l[row.index], { name: text.trim() });
                        root.changed(l);
                    }
                }
                Controls.ToolButton { icon.name: "go-up"; text: "Move up"; display: Controls.AbstractButton.IconOnly; enabled: row.index > 0; onClicked: root.move(row.index, -1) }
                Controls.ToolButton { icon.name: "go-down"; text: "Move down"; display: Controls.AbstractButton.IconOnly; enabled: row.index < root.bookmarks.length - 1; onClicked: root.move(row.index, 1) }
                Controls.ToolButton {
                    icon.name: "edit-delete"
                    text: "Remove"
                    display: Controls.AbstractButton.IconOnly
                    onClicked: { const l = root.bookmarks.slice(); l.splice(row.index, 1); root.changed(l); }
                }
            }
        }
    }
}
