import QtQuick
import QtQuick.Controls.Basic
import Loom
import qs.DCommon.Common
import qs.DCommon.Widgets

// A page of Loom ARC's own made of settings rows: a title with its actions, then the rows on the page's gutter.
DFlickable {
    id: root
    property alias title: head.title
    property alias actions: head.actions
    default property alias body: col.data
    readonly property real margin: Style.spacingXL
    contentHeight: col.y + col.height + (Style.spacingXL + Style.spacingS) + Ui.pageEndInset
    clip: true

    PageHeader { id: head; x: root.margin; width: root.width - root.margin * 2; bottomPadding: Style.spacingL }
    Column {
        id: col
        x: root.margin
        y: head.height
        width: root.width - root.margin * 2
        spacing: 2
    }
}
