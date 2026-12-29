import QtQuick
import Loom
import qs.DCommon.Common

// A page's head, dux-music's: the title (Loom's serif face, sans for CJK) over a count line, and the page's own buttons at
// the right end of the title's line. Under the title when the page is too narrow. Give it the page's width when it has buttons.
Item {
    id: root
    property alias title: titleText.text
    property alias subtitle: subtitleText.text
    property int titleSize: Ui.titleSize
    // > 0: the title line keeps this height (text centred in it) whichever face the title
    // takes (serif for Latin, sans for CJK), so what sits under it doesn't move between titles.
    property real titleHeight: 0
    property real bottomPadding: 0
    default property alias actions: actionRow.data
    readonly property alias actionSlot: actionRow
    readonly property bool hasActions: actionRow.implicitWidth > 0
    readonly property bool stacked: hasActions && Ui.compact
    // On a phone the title wraps to two lines inside the window (the page margins taken off).
    readonly property real maxTitleWidth: Ui.compact && Window.width > 0 ? Window.width - 72 : 10000
    readonly property real textRoom: hasActions && !stacked ? Math.max(120, width - actionRow.implicitWidth - Style.spacingL) : width

    implicitWidth: Math.min(maxTitleWidth, Math.max(titleText.implicitWidth, subtitleText.visible ? subtitleText.implicitWidth : 0))
    implicitHeight: bottomPadding + (stacked ? texts.implicitHeight + Style.spacingM + actionRow.implicitHeight : Math.max(texts.implicitHeight, actionRow.implicitHeight))

    Column {
        id: texts
        width: root.textRoom
        y: root.stacked ? 0 : (root.implicitHeight - root.bottomPadding - implicitHeight) / 2
        spacing: Style.spacingXXS
        LineText {
            id: titleText
            width: parent.width
            wrapMode: Ui.compact ? Text.WordWrap : Text.NoWrap
            maximumLineCount: 2
            height: root.titleHeight > 0 ? root.titleHeight : implicitHeight
            font.family: Ui.displayFamily(text)
            font.weight: Ui.displayWeight(text)
            font.pixelSize: root.titleSize
            color: Style.onSurface
            renderType: Text.QtRendering
        }
        LineText {
            id: subtitleText
            width: parent.width
            visible: text !== ""
            color: Style.onSurfaceVariant
        }
    }
    Row {
        id: actionRow
        spacing: Style.spacingS
        x: root.stacked ? 0 : root.width - implicitWidth
        y: root.stacked ? texts.implicitHeight + Style.spacingM : (root.implicitHeight - root.bottomPadding - implicitHeight) / 2
    }
}
