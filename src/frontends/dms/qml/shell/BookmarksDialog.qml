import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's bookmarks: "Add bookmark…" (name it) and "Manage bookmarks" (rename, reorder, remove).
// M3 basic dialog; the list itself lives in Main (win.bookmarks, saved in DuxRoon's settings).
Popup {
    id: root
    focus: true
    property string mode: "add"          // "add" | "manage"
    property var bookmarks: []
    property string suggestedName: ""
    signal added(string name)
    signal changed(var list)

    modal: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(480, parent ? parent.width - 48 : 480)
    padding: Ui.spacingXL
    background: Rectangle { color: Theme.surfaceContainerHigh; radius: Theme.radius("xl") }
    Overlay.modal: Rectangle { color: Theme.withAlpha(Theme.scrim, 0.32) }
    onAboutToShow: { nameField.text = root.suggestedName; if (mode === "add") nameField.forceActiveFocus(); }

    function move(i, d) {
        const l = root.bookmarks.slice();
        const [b] = l.splice(i, 1);
        l.splice(i + d, 0, b);
        root.changed(l);
    }

    contentItem: Column {
        Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        spacing: Ui.spacingL
        StyledText { text: root.mode === "add" ? "Add bookmark" : "Bookmarks"; font.pixelSize: Ui.fontSizeXXLarge }

        Rectangle {
            visible: root.mode === "add"
            width: parent.width; height: 48
            radius: Theme.radius("xs")
            color: Theme.surfaceContainerHighest
            border.width: nameField.activeFocus ? 2 : 0
            border.color: Theme.primary
            TextInput {
                id: nameField
                anchors.fill: parent
                anchors.leftMargin: Ui.spacingL; anchors.rightMargin: Ui.spacingL
                verticalAlignment: TextInput.AlignVCenter
                font.family: Theme.fontFamily; font.pixelSize: Ui.fontSizeLarge
                color: Theme.onSurface
                selectByMouse: true
                onAccepted: if (text.trim() !== "") { root.added(text.trim()); root.close(); }
            }
        }

        StyledText {
            visible: root.mode === "manage" && root.bookmarks.length === 0
            text: "You don't have any bookmarks."
            color: Theme.onSurfaceVariant
        }
        Column {
            visible: root.mode === "manage"
            width: parent.width
            spacing: 2
            Repeater {
                model: root.mode === "manage" ? root.bookmarks : []
                delegate: ListRow {
                    id: row
                    required property var modelData
                    required property int index
                    width: parent.width; height: 56
                    first: index === 0; last: index === root.bookmarks.length - 1
                    TextInput {
                        anchors.left: parent.left
                        anchors.right: tools.left
                        anchors.rightMargin: Ui.spacingS
                        anchors.verticalCenter: parent.verticalCenter
                        text: row.modelData.name
                        font.family: Theme.fontFamily; font.pixelSize: Ui.fontSizeLarge
                        color: Theme.onSurface
                        selectByMouse: true
                        clip: true
                        onEditingFinished: if (text.trim() !== "" && text !== row.modelData.name) {
                            const l = root.bookmarks.slice();
                            l[row.index] = Object.assign({}, l[row.index], { name: text.trim() });
                            root.changed(l);
                        }
                    }
                    Row {
                        id: tools
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: Ui.spacingXS
                        DIconButton { icon: "arrow_upward"; enabled: row.index > 0; tooltip: "Move up"; onClicked: root.move(row.index, -1) }
                        DIconButton { icon: "arrow_downward"; enabled: row.index < root.bookmarks.length - 1; tooltip: "Move down"; onClicked: root.move(row.index, 1) }
                        DIconButton {
                            icon: "delete"
                            tooltip: "Remove"
                            onClicked: { const l = root.bookmarks.slice(); l.splice(row.index, 1); root.changed(l); }
                        }
                    }
                }
            }
        }

        Row {
            anchors.right: parent.right
            spacing: Ui.spacingS
            DButton { visible: root.mode === "add"; variant: "text"; text: "Cancel"; onClicked: root.close() }
            DButton {
                variant: "text"
                text: root.mode === "add" ? "Save" : "Done"
                enabled: root.mode !== "add" || nameField.text.trim() !== ""
                onClicked: {
                    if (root.mode === "add")
                        root.added(nameField.text.trim());
                    root.close();
                }
            }
        }
    }
}
