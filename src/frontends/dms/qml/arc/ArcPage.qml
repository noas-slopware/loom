import QtQuick
import QtQuick.Controls.Basic
import Loom

// A page of Loom ARC's own made of settings rows: a title with its actions, then the rows on the page's gutter.
Flickable {
    id: root
    property alias title: head.title
    property alias actions: actionRow.data
    default property alias body: col.data
    readonly property real margin: Ui.spacingXL
    contentHeight: col.y + col.height + Ui.spacingXXL
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar {}
    SmoothWheel {}

    // Compact windows: the actions go under a title they have no room beside.
    readonly property bool stacked: Ui.compact && actionRow.width > 0
    PageHeader { id: head; x: root.margin; bottomPadding: Ui.spacingM }
    Row {
        id: actionRow
        x: root.stacked ? root.margin : root.width - root.margin - width
        y: root.stacked ? head.height : (head.height - Ui.spacingM - height) / 2
        spacing: Ui.spacingS
    }
    Column {
        id: col
        x: root.margin
        y: head.height + (root.stacked ? actionRow.height + Ui.spacingM : 0)
        width: root.width - root.margin * 2
        spacing: 2
    }
}
