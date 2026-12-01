import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's Genres editor (genre ⋮ > Edit...): the parent genre and the description, each either what
// the metadata says or a custom value (genre_edit.*_use_meta / *_use_custom). Save writes only what
// changed (the Core's Library::Edit, via Roon.saveGenreEdit).
SheetDialog {
    id: dialog
    property string genre
    readonly property var ed: Roon.genreEdit || ({})
    readonly property bool ready: ed.name === genre && !ed.loading && !ed.failed
    property bool parentCustom: false
    property string parentOid: ""
    property bool descriptionCustom: false
    readonly property var choices: [{ oid: "", name: "No parent" }].concat(ed.choices || [])

    title: "Genres editor"
    standardButtons: Kirigami.Dialog.NoButton
    padding: Kirigami.Units.largeSpacing
    preferredWidth: Kirigami.Units.gridUnit * 30

    // name is what the dialog shows; the genre is asked for by its object when the row has one.
    function openFor(name, oid) {
        genre = name;
        if (oid) Roon.muse("loadGenreEdit", { oid: oid });
        else Roon.loadGenreEdit(name);
        open();
    }
    function seed() {
        parentCustom = !!ed.parentCustom;
        parentOid = ed.parentEditOid && ed.parentEditOid !== "0" ? ed.parentEditOid : "";
        descriptionCustom = !!ed.descriptionCustom;
        // Custom starts from the edit, or from the metadata text to change (Roon's "copy metadata").
        descField.text = ed.descriptionCustom ? (ed.descriptionEdit || "") : (ed.descriptionMeta || "");
    }
    onReadyChanged: if (ready) seed()

    customFooterActions: [
        Kirigami.Action { text: "Cancel"; icon.name: "dialog-cancel"; onTriggered: dialog.close() },
        Kirigami.Action {
            text: "Save"
            icon.name: "document-save"
            enabled: dialog.ready
            onTriggered: {
                Roon.saveGenreEdit({ parentCustom: dialog.parentCustom, parentOid: dialog.parentOid,
                                     descriptionCustom: dialog.descriptionCustom, description: descField.text });
                dialog.close();
            }
        }
    ]

    ColumnLayout {
        spacing: Kirigami.Units.largeSpacing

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

        ColumnLayout {
            Layout.fillWidth: true
            visible: dialog.ready
            spacing: Kirigami.Units.smallSpacing
            Kirigami.Heading { level: 4; text: "Parent genre" }
            Controls.RadioButton {
                text: "From metadata"
                checked: !dialog.parentCustom
                onClicked: dialog.parentCustom = false
            }
            Controls.Label {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.gridUnit * 1.6
                visible: !dialog.parentCustom
                text: dialog.ed.parentMeta || "No value"
                color: dialog.ed.parentMeta ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor
                elide: Text.ElideRight
            }
            Controls.RadioButton {
                text: "Custom"
                checked: dialog.parentCustom
                onClicked: dialog.parentCustom = true
            }
            Controls.ComboBox {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.gridUnit * 1.6
                visible: dialog.parentCustom
                model: dialog.choices
                textRole: "name"
                currentIndex: Math.max(0, dialog.choices.findIndex(c => c.oid === dialog.parentOid))
                onActivated: idx => dialog.parentOid = dialog.choices[idx].oid
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            visible: dialog.ready
            spacing: Kirigami.Units.smallSpacing
            Kirigami.Heading { level: 4; text: "Description" }
            Controls.RadioButton {
                text: "From metadata"
                checked: !dialog.descriptionCustom
                onClicked: dialog.descriptionCustom = false
            }
            Controls.Label {
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.gridUnit * 1.6
                visible: !dialog.descriptionCustom
                text: dialog.ed.descriptionMeta || "No value"
                color: dialog.ed.descriptionMeta ? Kirigami.Theme.textColor : Kirigami.Theme.disabledTextColor
                wrapMode: Text.Wrap
                maximumLineCount: 6
                elide: Text.ElideRight
            }
            Controls.RadioButton {
                text: "Custom"
                checked: dialog.descriptionCustom
                onClicked: dialog.descriptionCustom = true
            }
            Controls.TextArea {
                id: descField
                Layout.fillWidth: true
                Layout.leftMargin: Kirigami.Units.gridUnit * 1.6
                Layout.preferredHeight: Kirigami.Units.gridUnit * 9
                visible: dialog.descriptionCustom
                wrapMode: TextEdit.Wrap
            }
        }
    }
}
