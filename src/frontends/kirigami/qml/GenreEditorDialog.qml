import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's Genres editor (dialog_genre_edit, genre ⋮ > Edit...): "Parent genre" (the current genre or "Top-level genre"; "Prefer Roon data" or
// "Edit" with "Choose genre", which opens the genre tree) and "Description" (shown shortened with " (...)", "Copy", "No value" when empty;
// "Edit" opens the text editor). Save is for when something changed; it writes only what changed (Library::Edit, via Roon.saveGenreEdit).
SheetDialog {
    id: dialog
    property string genre
    readonly property var ed: Roon.genreEdit || ({})
    readonly property bool ready: ed.name === genre && !ed.loading && !ed.failed
    property bool parentCustom: false
    property string parentOid: ""
    property string parentName: ""
    property bool descriptionCustom: false
    property string description: ""
    property string shotAfter: ""

    readonly property string loadedParentOid: ed.parentEditOid && ed.parentEditOid !== "0" ? ed.parentEditOid : ""
    // Changed the way the Core's unit sees it: another choice, or another custom value.
    readonly property bool changed: ready && (parentCustom !== !!ed.parentCustom || (parentCustom && parentOid !== loadedParentOid)
                                              || descriptionCustom !== !!ed.descriptionCustom || (descriptionCustom && description !== (ed.descriptionEdit || "")))
    readonly property string shownParent: parentCustom ? (parentOid === "" ? "Top-level genre" : parentName) : (ed.parentMeta || "Top-level genre")
    readonly property string shownDescription: descriptionCustom ? description : (ed.descriptionMeta || "")

    title: "Genres editor"
    standardButtons: Kirigami.Dialog.NoButton
    padding: Kirigami.Units.largeSpacing
    preferredWidth: Kirigami.Units.gridUnit * 30

    // name is what the dialog shows; the genre is asked for by its object when the row has one.
    // A name like "Vocaloid~parent" also opens that sub-dialog (screenshots: parent, text, error).
    function openFor(name, oid) {
        const parts = String(name).split("~");
        genre = parts[0];
        shotAfter = parts.length > 1 ? parts[1] : "";
        if (oid) Roon.muse("loadGenreEdit", { oid: oid });
        else Roon.loadGenreEdit(genre);
        open();
    }
    function seed() {
        parentCustom = !!ed.parentCustom;
        parentOid = loadedParentOid;
        parentName = ed.parentEdit || "";
        descriptionCustom = !!ed.descriptionCustom;
        // Custom starts from the edit, or from the metadata text to change (Roon's "copy metadata").
        description = ed.descriptionCustom ? (ed.descriptionEdit || "") : (ed.descriptionMeta || "");
        if (shotAfter === "parent") parentPicker.openFor(genre);
        else if (shotAfter === "text") { descriptionCustom = true; textEditor.openFor("Description", description); }
        else if (shotAfter === "error") { parentCustom = true; parentPicker.openFor(genre); parentPicker.invalid = true; }
        else if (shotAfter === "save") { parentCustom = true; parentOid = "g5"; parentName = "Classical"; descriptionCustom = true; description = "My own description."; save(); }
        shotAfter = "";
    }
    onReadyChanged: if (ready) seed()
    onClosed: Roon.muse("editPickerClear")
    function save() {
        Roon.saveGenreEdit({ parentCustom: parentCustom, parentOid: parentOid, descriptionCustom: descriptionCustom, description: description });
        close();
    }
    function shortText(t) { return t.length > 220 ? t.substring(0, 220).replace(/\s+\S*$/, "") + " (...)" : t; }
    function copyDescription() {
        clip.text = shownDescription;
        clip.selectAll();
        clip.copy();
        if (Router.window)
            Router.window.showPassiveNotification(shownDescription !== "" ? "Copied to clipboard" : "Failed to copy to clipboard");
    }

    footerActions: [
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: dialog.close() },
        Kirigami.Action {
            text: "Save"
            icon.name: "document-save"
            enabled: dialog.changed
            onTriggered: dialog.save()
        }
    ]

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing
        TextEdit { id: clip; visible: false }

        Controls.Label {
            Layout.fillWidth: true
            text: dialog.genre
            font.weight: Font.DemiBold
            elide: Text.ElideRight
        }
        Controls.Label {
            Layout.fillWidth: true
            visible: !dialog.ready
            text: dialog.ed.failed ? "Roon didn't send this genre's details." : "Loading…"
            color: Kirigami.Theme.disabledTextColor
        }

        // ---------------------------------------------------------------- Parent genre
        ColumnLayout {
            Layout.fillWidth: true
            visible: dialog.ready
            spacing: Kirigami.Units.smallSpacing
            RowLayout {
                Layout.fillWidth: true
                Controls.Label { Layout.fillWidth: true; text: "Parent genre"; font.weight: Font.DemiBold }
                Controls.ComboBox {
                    Layout.preferredWidth: Kirigami.Units.gridUnit * 9.5
                    model: ["Prefer Roon data", "Edit"]
                    currentIndex: dialog.parentCustom ? 1 : 0
                    onActivated: idx => dialog.parentCustom = idx === 1
                }
            }
            Controls.Label {
                Layout.fillWidth: true
                text: dialog.shownParent
                wrapMode: Text.Wrap
                color: dialog.parentCustom || dialog.ed.parentMeta ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor
            }
            Controls.Button {
                visible: dialog.parentCustom
                icon.name: "view-list-tree"
                text: "Choose genre"
                onClicked: parentPicker.openFor(dialog.genre)
            }
        }

        // ---------------------------------------------------------------- Description
        ColumnLayout {
            Layout.fillWidth: true
            visible: dialog.ready
            spacing: Kirigami.Units.smallSpacing
            RowLayout {
                Layout.fillWidth: true
                Controls.Label { Layout.fillWidth: true; text: "Description"; font.weight: Font.DemiBold }
                Controls.ComboBox {
                    Layout.preferredWidth: Kirigami.Units.gridUnit * 9.5
                    model: ["Prefer Roon data", "Edit"]
                    currentIndex: dialog.descriptionCustom ? 1 : 0
                    onActivated: idx => {
                        dialog.descriptionCustom = idx === 1;
                        if (idx === 1 && dialog.description === "")
                            dialog.description = dialog.ed.descriptionMeta || "";
                    }
                }
            }
            Controls.Label {
                Layout.fillWidth: true
                text: dialog.shownDescription === "" ? "No value" : dialog.shortText(dialog.shownDescription)
                wrapMode: Text.Wrap
                color: dialog.shownDescription === "" ? Kirigami.Theme.disabledTextColor : Kirigami.Theme.textColor
            }
            Flow {
                Layout.fillWidth: true
                spacing: Kirigami.Units.smallSpacing
                Controls.Button {
                    visible: dialog.shownDescription !== ""
                    icon.name: "edit-copy"
                    text: "Copy"
                    onClicked: dialog.copyDescription()
                }
                Controls.Button {
                    visible: dialog.descriptionCustom
                    icon.name: "document-edit"
                    text: "Edit"
                    onClicked: textEditor.openFor("Description", dialog.description)
                }
            }
        }
    }

    ParentGenrePicker {
        id: parentPicker
        onChosen: (oid, name) => {
            dialog.parentCustom = true;
            dialog.parentOid = oid;
            dialog.parentName = name;
        }
    }
    TextEditorDialog {
        id: textEditor
        onSaved: text => dialog.description = text
    }
}
