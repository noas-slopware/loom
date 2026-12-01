import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's Genres editor (genre ⋯ > Edit...): Parent genre and Description, each either the
// metadata value or a custom one (genre_edit.*_use_meta / *_use_custom). Save writes only what
// changed (Library::Edit). M3 basic dialog like Zone settings.
Popup {
    id: root
    focus: true
    property string genre
    readonly property var ed: Roon.genreEdit
    readonly property bool ready: ed.name === genre && !ed.loading && !ed.failed
    // The choices being edited (seeded from the Core's GenreEditInfo when it arrives).
    property bool parentCustom: false
    property string parentOid: ""
    property string parentName: ""
    property bool descriptionCustom: false
    modal: true
    anchors.centerIn: Overlay.overlay
    width: Math.min(560, parent ? parent.width - 48 : 560)
    padding: Ui.spacingXL
    background: Rectangle { color: Theme.surfaceContainerHigh; radius: Theme.radius("xl") }
    Overlay.modal: Rectangle { color: Theme.withAlpha(Theme.scrim, 0.32) }
    onAboutToShow: Roon.loadGenreEdit(genre)
    onReadyChanged: if (ready) seed()
    function seed() {
        parentCustom = !!ed.parentCustom;
        parentOid = ed.parentEditOid && ed.parentEditOid !== "0" ? ed.parentEditOid : "";
        parentName = ed.parentEdit || "";
        descriptionCustom = !!ed.descriptionCustom;
        // Custom starts from the edit, or from the metadata text to change (Roon's "copy metadata").
        descField.text = ed.descriptionCustom ? (ed.descriptionEdit || "") : (ed.descriptionMeta || "");
    }

    component Label: StyledText { color: Theme.onSurfaceVariant; font.pixelSize: Ui.fontSizeSmall }

    contentItem: Column {
        Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        spacing: Ui.spacingL
        Column {
            spacing: 2
            StyledText { width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone; text: "Genres editor"; font.pixelSize: Ui.fontSizeXXLarge }
            StyledText { text: root.genre; color: Theme.onSurfaceVariant }
        }
        StyledText {
            visible: !root.ready
            text: root.ed.failed ? "Roon didn't send this genre's details." : "Loading…"
            color: Theme.onSurfaceVariant
        }

        // --- Parent genre ------------------------------------------------------------------------
        Column {
            visible: root.ready
            width: parent.width
            spacing: Ui.spacingS
            Label { text: "Parent genre" }
            ConnectedButtonGroup {
                objectName: "parentChoice"
                buttonHeight: Ui.buttonHeightXS
                value: root.parentCustom ? "custom" : "meta"
                options: [{ text: "From metadata", value: "meta" }, { text: "Custom", value: "custom" }]
                onSelected: v => root.parentCustom = v === "custom"
            }
            StyledText {
                visible: !root.parentCustom
                text: root.ed.parentMeta || "No value"
                color: root.ed.parentMeta ? Theme.onSurface : Theme.onSurfaceVariant
            }
            DButton {
                id: parentPick
                objectName: "parentPick"
                visible: root.parentCustom
                variant: "tonal"
                buttonHeight: Ui.buttonHeightXS
                text: root.parentName || "No parent"
                iconName: "arrow_drop_down"
                iconTrailing: true
                onClicked: {
                    const p = parentPick.mapToItem(root.contentItem, 0, parentPick.height + Ui.spacingXS);
                    parentMenu.x = p.x;
                    parentMenu.y = p.y;
                    parentMenu.open();
                }
            }
            DMenu {
                id: parentMenu
                items: [{ text: "No parent", action: "" }].concat((root.ed.choices || []).map(c => ({ text: c.name, action: c.oid })))
                onTriggered: action => {
                    root.parentOid = action;
                    const c = (root.ed.choices || []).find(x => x.oid === action);
                    root.parentName = c ? c.name : "";
                }
            }
        }

        // --- Description -------------------------------------------------------------------------
        Column {
            visible: root.ready
            width: parent.width
            spacing: Ui.spacingS
            Label { text: "Description" }
            ConnectedButtonGroup {
                objectName: "descriptionChoice"
                buttonHeight: Ui.buttonHeightXS
                value: root.descriptionCustom ? "custom" : "meta"
                options: [{ text: "From metadata", value: "meta" }, { text: "Custom", value: "custom" }]
                onSelected: v => root.descriptionCustom = v === "custom"
            }
            StyledText {
                visible: !root.descriptionCustom
                width: parent.width
                text: root.ed.descriptionMeta || "No value"
                color: root.ed.descriptionMeta ? Theme.onSurface : Theme.onSurfaceVariant
                wrapMode: Text.WordWrap
                maximumLineCount: 6
                elide: Text.ElideRight
            }
            Rectangle {
                visible: root.descriptionCustom
                width: parent.width
                height: 180
                radius: Theme.radius("xs")
                color: Theme.surfaceContainerHighest
                border.width: descField.activeFocus ? 2 : 0
                border.color: Theme.primary
                Flickable {
                    id: descFlick
                    anchors.fill: parent
                    anchors.margins: Ui.spacingM
                    contentHeight: descField.implicitHeight
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    TextEdit {
                        id: descField
                        width: descFlick.width
                        wrapMode: TextEdit.Wrap
                        font.family: Theme.fontFamily
                        font.pixelSize: Ui.fontSizeMedium
                        color: Theme.onSurface
                        selectByMouse: true
                    }
                }
            }
        }

        Row {
            anchors.right: parent.right
            spacing: Ui.spacingS
            DButton { variant: "text"; text: "Cancel"; onClicked: root.close() }
            DButton {
                objectName: "genreEditSave"
                variant: "filled"
                text: "Save"
                enabled: root.ready
                onClicked: {
                    Roon.saveGenreEdit({ parentCustom: root.parentCustom, parentOid: root.parentOid,
                                         descriptionCustom: root.descriptionCustom, description: descField.text });
                    root.close();
                }
            }
        }
    }
}
