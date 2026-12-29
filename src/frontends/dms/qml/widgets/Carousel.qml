import QtQuick
import Loom
import qs.DCommon.Common

// Horizontal multi-browse row (M3 carousel, uncontained): items snap, the last
// visible one is cut off to show there's more. Arrow buttons page through it on desktop.
Item {
    id: root
    property alias model: view.model
    property alias delegate: view.delegate
    property real itemWidth: Ui.coverCell
    property real itemHeight: 240
    property string title
    property Component headerExtra
    // Roon's shelf header: ‹ › page the row, MORE opens the whole list. The arrows hide
    // when everything already fits.
    property bool showArrows: true
    property bool showMore: false
    readonly property int fitCount: Math.max(1, Math.floor((width + view.spacing) / (itemWidth + view.spacing)))
    readonly property alias count: view.count
    signal moreClicked

    // Compact windows put the header's extra (tabs) on a line of its own and swipe instead of arrows.
    readonly property bool stacked: Ui.compact && headerExtra !== null
    implicitHeight: head.height + Style.spacingM + itemHeight

    Item {
        id: head
        width: parent.width
        height: root.stacked ? 40 + 44 : 40
        LineText {
            id: titleText
            text: root.title
            font.pixelSize: Math.round(Style.fontSizeXLarge * 1.1)
            font.weight: Style.fontWeightMedium
            y: (40 - height) / 2
            width: Math.min(implicitWidth, parent.width - 90)
        }
        Loader {
            x: root.stacked ? 0 : titleText.width + Style.spacingL
            y: root.stacked ? 44 : (40 - height) / 2
            sourceComponent: root.headerExtra
        }
        Row {
            anchors.right: parent.right
            y: (40 - height) / 2
            spacing: 2
            LoomIconButton { iconName: "chevron_left"; variant: "tonal"; visible: !Ui.compact && root.showArrows && view.contentWidth > view.width; enabled: !view.atXBeginning; tooltipText: "Previous"; onClicked: view.page(-1) }
            LoomIconButton { iconName: "chevron_right"; variant: "tonal"; visible: !Ui.compact && root.showArrows && view.contentWidth > view.width; enabled: !view.atXEnd; tooltipText: "Next"; onClicked: view.page(1) }
            Item { width: Style.spacingS - 2; height: 1; visible: root.showMore }
            LoomButton {
                visible: root.showMore
                variant: "tonal"
                text: "More"
                buttonHeight: Style.buttonHeightXS
                anchors.verticalCenter: parent.verticalCenter
                onClicked: root.moreClicked()
            }
        }
    }
    // Clipped a little outside the row: a tile's surface reaches past its art.
    Item {
        anchors.top: head.bottom
        anchors.topMargin: Style.spacingM - Style.spacingS
        x: -Style.spacingS
        width: parent.width + Style.spacingS * 2
        height: root.itemHeight + Style.spacingS * 2
        clip: true
        ListView {
            id: view
            x: Style.spacingS
            y: Style.spacingS
            width: root.width
            height: root.itemHeight
            orientation: ListView.Horizontal
            spacing: Style.spacingL
            displayMarginBeginning: Style.spacingS
            displayMarginEnd: Style.spacingS
            snapMode: ListView.SnapToItem
            boundsBehavior: Flickable.StopAtBounds
            flickDeceleration: 4000
            highlightRangeMode: ListView.NoHighlightRange
            // The arrows go on by what is in view, onto a whole item.
            function page(dir) {
                const step = root.itemWidth + spacing, from = pager.running ? pager.to : contentX;
                const at = Math.round((from - originX) / step) + dir * root.fitCount;
                pager.stop();
                pager.to = Math.max(originX, Math.min(originX + contentWidth - width, originX + at * step));
                if (Style.reduceMotion) contentX = pager.to; else pager.start();
            }
            NumberAnimation { id: pager; target: view; property: "contentX"; duration: Ui.moveNormal; easing.type: Easing.BezierSpline; easing.bezierCurve: Ui.curves.emphasized }
        }
    }
}
