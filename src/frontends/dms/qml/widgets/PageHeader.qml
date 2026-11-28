import QtQuick
import Loom

// Roon's big serif page title with a count line under it.
Column {
    property alias title: titleText.text
    property alias subtitle: subtitleText.text
    property int titleSize: Ui.fontSizeDisplayLarge
    // > 0: the title line keeps this height (text centred in it) whichever face the title
    // takes (serif for Latin, sans for CJK), so what sits under it doesn't move between titles.
    property real titleHeight: 0
    spacing: Ui.spacingXS

    StyledText {
        id: titleText
        height: parent.titleHeight > 0 ? parent.titleHeight : implicitHeight
        font.family: Ui.displayFamily(text)
        font.weight: Ui.displayWeight(text)
        font.pixelSize: parent.titleSize
        color: Theme.onSurface
        renderType: Text.QtRendering
    }
    StyledText {
        id: subtitleText
        visible: text !== ""
        color: Theme.onSurfaceVariant
    }
}
