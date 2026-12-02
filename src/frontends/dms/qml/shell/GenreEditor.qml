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

    // dialog_edit_parent_genre: "Filter Roon genres", the genre tree, a tap picks the parent; "Make top-level genre".
    DDialog {
        id: parentPicker
        readonly property var items: Roon.editPicker.kind === "genres" ? Roon.editPicker.items || [] : []
        heading: "Parent genre"
        bodySpacing: 2
        function begin() { Roon.muse("editPicker", { kind: "genres", filter: "" }); open(); }
        // A genre can't sit under itself or under one of its own subgenres.
        function invalid(g) {
            let cur = g;
            for (let i = 0; cur && i < 64; i++) {
                if (cur.name === root.genre || (root.ed.oid && cur.oid === root.ed.oid)) return true;
                cur = parentPicker.items.find(x => x.oid === cur.parent);
            }
            return false;
        }
        DTextField { width: parent.width; label: "Filter Roon genres"; placeholder: "Genre"; onEdited: Roon.muse("editPicker", { kind: "genres", filter: text.trim() }) }
        Repeater {
            model: parentPicker.items
            delegate: ListRow {
                required property var modelData
                required property int index
                width: parentPicker.availableWidth
                height: 40
                first: index === 0
                last: index === parentPicker.items.length - 1
                onClicked: { if (parentPicker.invalid(modelData)) { badParent.open(); return; } root.parentOid = modelData.oid; root.parentName = modelData.name; parentPicker.close(); }
                StyledText { x: (modelData.level || 0) * Ui.spacingL; anchors.verticalCenter: parent.verticalCenter; text: modelData.name }
            }
        }
        buttons: [
            DButton { variant: "text"; text: "Make top-level genre"; onClicked: { root.parentOid = ""; root.parentName = ""; parentPicker.close(); } },
            DButton { variant: "text"; text: "Cancel"; onClicked: parentPicker.close() }
        ]
        onClosed: Roon.muse("editPickerClear")
    }
    DDialog {
        id: badParent
        heading: "Error"
        StyledText { width: parent.width; text: "A genre's parent can not be set to itself or one of its subgenres."; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        buttons: [ DButton { variant: "text"; text: "OK"; onClicked: badParent.close() } ]
    }
    DDialog { id: copiedTip; heading: "Copied to clipboard"; buttons: [ DButton { variant: "text"; text: "OK"; onClicked: copiedTip.close() } ] }
    TextEditorDialog { id: textEd; onSaved: t => descField.text = t }

    contentItem: Column {
        Keys.onTabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        Keys.onBacktabPressed: ev => { const w = Window.window; if (w && w.activeFocusItem) w.activeFocusItem.nextItemInFocusChain(false).forceActiveFocus(Qt.TabFocusReason); ev.accepted = true; }
        spacing: Ui.spacingL
        Column {
            width: parent.width
            spacing: 2
            StyledText { width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone; text: "Genres editor"; font.pixelSize: Ui.fontSizeXXLarge }
            StyledText { text: root.genre; color: Theme.onSurfaceVariant }
        }
        StyledText {
            visible: !root.ready
            text: root.ed.failed ? "Your Roon Server didn't send this genre's details." : "Loading…"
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
                options: [{ text: "Prefer Roon?", value: "meta" }, { text: "Edit", value: "custom" }]
                onSelected: v => root.parentCustom = v === "custom"
            }
            StyledText {
                visible: !root.parentCustom
                text: root.ed.parentMeta || "Top-level genre"
                color: root.ed.parentMeta ? Theme.onSurface : Theme.onSurfaceVariant
            }
            DButton {
                id: parentPick
                objectName: "parentPick"
                visible: root.parentCustom
                variant: "tonal"
                buttonHeight: Ui.buttonHeightXS
                text: root.parentName || "Top-level genre"
                iconName: "arrow_drop_down"
                iconTrailing: true
                onClicked: parentPicker.begin()
            }
            LinkText { visible: root.parentCustom; text: "Choose genre"; color: Theme.primary; onActivated: parentPicker.begin() }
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
                options: [{ text: "Prefer Roon?", value: "meta" }, { text: "Edit", value: "custom" }]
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
            // Roon's description row: the text shortened with " (...)", "Copy", and "Edit" (dialog_texteditor).
            StyledText {
                visible: root.descriptionCustom
                width: parent.width
                text: descField.text === "" ? "No value" : descField.text.length > 240 ? descField.text.slice(0, 240) + " (...)" : descField.text
                color: descField.text === "" ? Theme.onSurfaceVariant : Theme.onSurface
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
            }
            Row {
                visible: root.descriptionCustom
                spacing: Ui.spacingS
                DButton { variant: "tonal"; iconName: "edit"; text: "Edit"; buttonHeight: Ui.buttonHeightXS; onClicked: textEd.begin("Description", descField.text) }
                DButton { variant: "text"; iconName: "content_copy"; text: "Copy"; buttonHeight: Ui.buttonHeightXS; enabled: descField.text !== ""; onClicked: { genreClip.copy(descField.text); copiedTip.open(); } }
            }
            ClipboardHelper { id: genreClip }
            Rectangle {
                visible: false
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
