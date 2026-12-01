import QtQuick
import QtQuick.Controls.Basic
import Loom

// Roon's dialog_texteditor: a titled multi-line input, "Save" (returns the text when it changed) and "Cancel", which asks
// before throwing away changes (texteditor_confirm_discard).
DDialog {
    id: root
    property string original: ""
    signal saved(string text)
    dialogWidth: 600
    closePolicy: Popup.NoAutoClose
    function begin(title, text) { heading = title; original = text || ""; area.text = original; open(); area.forceActiveFocus(); }
    function cancel() { if (area.text !== original) discard.open(); else close(); }
    Rectangle {
        width: parent.width
        height: 260
        radius: Theme.radius("xs")
        color: Theme.surfaceContainerHighest
        border.width: area.activeFocus ? 2 : 0
        border.color: Theme.primary
        Flickable {
            id: fl
            anchors.fill: parent
            anchors.margins: Ui.spacingM
            contentHeight: area.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            TextEdit { id: area; width: fl.width; wrapMode: TextEdit.Wrap; font.family: Theme.fontFamily; font.pixelSize: Ui.fontSizeMedium; color: Theme.onSurface; selectByMouse: true }
        }
    }
    buttons: [
        DButton { variant: "text"; text: "Cancel"; onClicked: root.cancel() },
        DButton { variant: "filled"; text: "Save"; onClicked: { root.close(); if (area.text !== root.original) root.saved(area.text); } }
    ]
    ConfirmDialog { id: discard; heading: "Discard changes?"; message: "Are you sure you want to leave without saving your changes?"; confirmText: "Yes"; cancelText: "No"; onConfirmed: root.close() }
}
