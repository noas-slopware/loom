import QtQuick
import QtQuick.Controls.Basic
import qs.DCommon.Widgets
import Loom
import qs.DCommon.Common

// Roon's Genres editor (genre ⋯ > Edit...): Parent genre and Description, each either the
// metadata value or a custom one (genre_edit.*_use_meta / *_use_custom). Save writes only what
// changed (Library::Edit). M3 basic dialog like Zone settings.
LoomDialog {
    id: root
    property string genre
    readonly property var ed: Roon.genreEdit
    readonly property bool ready: ed.name === genre && !ed.loading && !ed.failed
    // The choices being edited (seeded from the Core's GenreEditInfo when it arrives).
    property bool parentCustom: false
    property string parentOid: ""
    property string parentName: ""
    property bool descriptionCustom: false
    dialogWidth: 560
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

    component Label: LineText { color: Style.onSurfaceVariant; font.pixelSize: Style.fontSizeSmall }

    // dialog_edit_parent_genre: "Filter Roon genres", the genre tree, a tap picks the parent; "Make top-level genre".
    Lazy {
        id: parentPicker
        LoomDialog {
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
            LoomTextField { width: parent.width; labelText: "Filter Roon genres"; placeholderText: "Genre"; onEdited: Roon.muse("editPicker", { kind: "genres", filter: text.trim() }) }
            Repeater {
                model: parentPicker.items
                delegate: ListRow {
                    required property var modelData
                    required property int index
                    width: parentPicker.availableWidth
                    height: 40
                    first: index === 0
                    last: index === parentPicker.items.length - 1
                    onClicked: { if (parentPicker.invalid(modelData)) { badParent.get().open(); return; } root.parentOid = modelData.oid; root.parentName = modelData.name; parentPicker.close(); }
                    LineText { x: (modelData.level || 0) * Style.spacingL; anchors.verticalCenter: parent.verticalCenter; text: modelData.name }
                }
            }
            buttons: [
                LoomButton { variant: "text"; text: "Make top-level genre"; onClicked: { root.parentOid = ""; root.parentName = ""; parentPicker.close(); } },
                LoomButton { variant: "text"; text: "Cancel"; onClicked: parentPicker.close() }
            ]
            onClosed: Roon.muse("editPickerClear")
        }
    }
    Lazy {
        id: badParent
        LoomDialog {
            id: badParent
            heading: "Error"
            LineText { width: parent.width; text: "A genre's parent can not be set to itself or one of its subgenres."; wrapMode: Text.WordWrap; elide: Text.ElideNone }
            buttons: [ LoomButton { variant: "text"; text: "OK"; onClicked: badParent.close() } ]
        }
    }
    Lazy { id: copiedTip; LoomDialog { id: copiedTip; heading: "Copied to clipboard"; buttons: [ LoomButton { variant: "text"; text: "OK"; onClicked: copiedTip.close() } ] } }
    Lazy { id: textEd; TextEditorDialog { onSaved: t => descField.text = t } }

    bodySpacing: Style.spacingL
    Column {
        width: parent.width
        spacing: 2
        LineText { width: parent.width; wrapMode: Text.WordWrap; elide: Text.ElideNone; text: "Genres editor"; font.pixelSize: Style.fontSizeXXLarge }
        LineText { text: root.genre; color: Style.onSurfaceVariant }
    }
    LineText {
        visible: !root.ready
        text: root.ed.failed ? "Your Roon Server didn't send this genre's details." : "Loading…"
        color: Style.onSurfaceVariant
    }

    // --- Parent genre ------------------------------------------------------------------------
    Column {
        visible: root.ready
        width: parent.width
        spacing: Style.spacingS
        Label { text: "Parent genre" }
        ConnectedButtonGroup {
            objectName: "parentChoice"
            buttonHeight: Style.buttonHeightXS
            value: root.parentCustom ? "custom" : "meta"
            options: [{ text: "Prefer Roon?", value: "meta" }, { text: "Edit", value: "custom" }]
            onSelected: v => root.parentCustom = v === "custom"
        }
        LineText {
            visible: !root.parentCustom
            text: root.ed.parentMeta || "Top-level genre"
            color: root.ed.parentMeta ? Style.onSurface : Style.onSurfaceVariant
        }
        LoomButton {
            id: parentPick
            objectName: "parentPick"
            visible: root.parentCustom
            variant: "tonal"
            buttonHeight: Style.buttonHeightXS
            text: root.parentName || "Top-level genre"
            iconName: "arrow_drop_down"
            iconTrailing: true
            onClicked: parentPicker.get().begin()
        }
        LinkText { visible: root.parentCustom; text: "Choose genre"; color: Style.primary; onActivated: parentPicker.get().begin() }
        ActionMenu {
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
        spacing: Style.spacingS
        Label { text: "Description" }
        ConnectedButtonGroup {
            objectName: "descriptionChoice"
            buttonHeight: Style.buttonHeightXS
            value: root.descriptionCustom ? "custom" : "meta"
            options: [{ text: "Prefer Roon?", value: "meta" }, { text: "Edit", value: "custom" }]
            onSelected: v => root.descriptionCustom = v === "custom"
        }
        LineText {
            visible: !root.descriptionCustom
            width: parent.width
            text: root.ed.descriptionMeta || "No value"
            color: root.ed.descriptionMeta ? Style.onSurface : Style.onSurfaceVariant
            wrapMode: Text.WordWrap
            maximumLineCount: 6
            elide: Text.ElideRight
        }
        // Roon's description row: the text shortened with " (...)", "Copy", and "Edit" (dialog_texteditor).
        LineText {
            visible: root.descriptionCustom
            width: parent.width
            text: descField.text === "" ? "No value" : descField.text.length > 240 ? descField.text.slice(0, 240) + " (...)" : descField.text
            color: descField.text === "" ? Style.onSurfaceVariant : Style.onSurface
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
        }
        Row {
            visible: root.descriptionCustom
            spacing: Style.spacingS
            LoomButton { variant: "tonal"; iconName: "edit"; text: "Edit"; buttonHeight: Style.buttonHeightXS; onClicked: textEd.get().begin("Description", descField.text) }
            LoomButton { variant: "text"; iconName: "content_copy"; text: "Copy"; buttonHeight: Style.buttonHeightXS; enabled: descField.text !== ""; onClicked: { genreClip.copy(descField.text); copiedTip.get().open(); } }
        }
        ClipboardHelper { id: genreClip }
        Rectangle {
            visible: false
            width: parent.width
            height: 180
            radius: Style.cornerRadiusXS
            color: Style.chipSurfaceNested
            border.width: descField.activeFocus ? 2 : 0
            border.color: Style.primary
            DFlickable {
                id: descFlick
                anchors.fill: parent
                anchors.margins: Style.spacingM
                contentHeight: descField.implicitHeight
                clip: true
                TextEdit {
                    id: descField
                    width: descFlick.width
                    wrapMode: TextEdit.Wrap
                    font.family: Style.fontFamily
                    font.pixelSize: Style.fontSizeMedium
                    color: Style.onSurface
                    selectByMouse: true
                }
            }
        }
    }
    buttons: [
        LoomButton { variant: "text"; text: "Cancel"; onClicked: root.close() },
        LoomButton {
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
    ]
}
