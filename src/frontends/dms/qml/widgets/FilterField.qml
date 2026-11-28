import QtQuick
import Loom

// Roon's "Filter" button that becomes a search field: the text goes out 300 ms after typing
// stops; Escape clears it and closes the field.
Row {
    id: root
    property bool open: false
    property string text: ""
    signal changed(string text)
    spacing: Ui.spacingXS
    Rectangle {
        visible: root.open
        width: 220
        height: Ui.buttonHeightXS
        radius: height / 2
        color: Theme.surfaceContainerHighest
        anchors.verticalCenter: parent.verticalCenter
        TextInput {
            id: input
            anchors.fill: parent
            anchors.leftMargin: Ui.spacingM
            anchors.rightMargin: Ui.spacingM
            verticalAlignment: TextInput.AlignVCenter
            font.family: Theme.fontFamily
            font.pixelSize: Ui.fontSizeMedium
            color: Theme.onSurface
            clip: true
            text: root.text
            onTextEdited: delay.restart()
            Keys.onEscapePressed: { text = ""; root.open = false; root.changed(""); }
        }
        Timer { id: delay; interval: 300; onTriggered: root.changed(input.text) }
    }
    DButton {
        variant: root.open ? "filled" : "tonal"
        text: "Filter"
        iconName: "search"
        buttonHeight: Ui.buttonHeightXS
        anchors.verticalCenter: parent.verticalCenter
        onClicked: {
            if (root.open) {
                input.text = "";
                root.open = false;
                if (root.text !== "")
                    root.changed("");
            } else {
                root.open = true;
                input.forceActiveFocus();
            }
        }
    }
}
