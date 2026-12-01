import QtQuick
import Loom

// Roon's MUSE intro (settings_dsp: shown from the logo, and for a filter without an editor of its own).
Rectangle {
    id: root
    implicitHeight: col.implicitHeight + Ui.spacingXL * 2
    radius: Theme.radius("l")
    color: Theme.surfaceContainerLow
    Column {
        id: col
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: Ui.spacingXL
        spacing: Ui.spacingM
        StyledText { width: parent.width; text: "MUSE"; font.pixelSize: Ui.fontSizeDisplay; font.weight: Ui.fontWeightBold; color: Theme.primary }
        StyledText { width: parent.width; text: "Precision audio control"; font.pixelSize: Ui.fontSizeXLarge; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        StyledText {
            width: parent.width
            text: "MUSE algorithmically alters the audio signal, using tools like EQ, upsampling, and more."
            color: Theme.onSurfaceVariant
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
        }
        StyledText {
            width: parent.width
            text: "No system is perfect. No room is perfect. No content is perfect. Roon offers a suite of algorithms that can be used to help all of them reach their full potential."
            color: Theme.onSurfaceVariant
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
        }
        StyledText {
            width: parent.width
            textFormat: Text.StyledText
            text: 'Learn more about MUSE on our <a href="http://go.roonlabs.com/Roon/dsp">knowledge base</a>.'
            linkColor: Theme.primary
            color: Theme.onSurfaceVariant
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
            onLinkActivated: link => Ui.openWebLink(link)
        }
    }
}
