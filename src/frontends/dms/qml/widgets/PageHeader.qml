import QtQuick
import Loom

// Roon's big serif page title with a count line under it.
Column {
    property alias title: titleText.text
    property alias subtitle: subtitleText.text
    property int titleSize: Ui.compact ? Ui.fontSizeDisplay : Ui.fontSizeDisplayLarge
    // > 0: the title line keeps this height (text centred in it) whichever face the title
    // takes (serif for Latin, sans for CJK), so what sits under it doesn't move between titles.
    property real titleHeight: 0
    spacing: Ui.spacingXS
    // On compact windows the title wraps to two lines inside the window (the page margins taken off)
    // instead of running past its edge. Not tied to the parent's width: a Column that sizes itself
    // from its children would loop.
    readonly property real maxTitleWidth: Window.width > 0 ? Window.width - 72 : 10000

    StyledText {
        id: titleText
        width: Ui.compact ? parent.maxTitleWidth : implicitWidth
        wrapMode: Ui.compact ? Text.WordWrap : Text.NoWrap
        maximumLineCount: 2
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
