import QtQuick
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common

// Roon's "Create tag" popup: a Name field, Create and Cancel. M3 basic dialog, like Add bookmark.
LoomDialog {
    id: root
    dialogWidth: 440
    onAboutToShow: { nameField.text = ""; nameField.forceActiveFocus(); }

    function create() {
        if (nameField.text.trim() === "")
            return;
        Roon.createTag(nameField.text.trim());
        root.close();
    }

    heading: "Create tag"
    bodySpacing: Style.spacingL
    LoomTextField { id: nameField; width: parent.width; labelText: "Name"; onAccepted: root.create() }
    buttons: [
        LoomButton { variant: "text"; text: "Cancel"; onClicked: root.close() },
        LoomButton { variant: "filled"; text: "Create"; enabled: nameField.text.trim() !== ""; onClicked: root.create() }
    ]
}
