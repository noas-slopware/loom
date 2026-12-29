import QtQuick
import Loom
import qs.DCommon.Common

// Roon's MUSE intro (settings_dsp: shown from the logo, and for a filter without an editor of its own).
Rectangle {
    id: root
    implicitHeight: col.implicitHeight + Style.spacingXL * 2
    radius: Style.cornerRadiusL
    color: Style.hostChipSurface
    Column {
        id: col
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: Style.spacingXL
        spacing: Style.spacingM
        LineText { width: parent.width; text: "MUSE"; font.pixelSize: Style.fontSizeDisplay; font.weight: Style.fontWeightBold; color: Style.primary }
        LineText { width: parent.width; text: "Precision audio control"; font.pixelSize: Style.fontSizeXLarge; wrapMode: Text.WordWrap; elide: Text.ElideNone }
        LineText {
            width: parent.width
            text: "MUSE algorithmically alters the audio signal, using tools like EQ, upsampling, and more."
            color: Style.onSurfaceVariant
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
        }
        LineText {
            width: parent.width
            text: "No system is perfect. No room is perfect. No content is perfect. Roon offers a suite of algorithms that can be used to help all of them reach their full potential."
            color: Style.onSurfaceVariant
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
        }
    }
}
