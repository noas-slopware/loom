import QtQuick
import Loom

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

    implicitHeight: head.height + Ui.spacingM + itemHeight

    Item {
        id: head
        width: parent.width
        height: 40
        StyledText {
            id: titleText
            text: root.title
            font.pixelSize: Ui.fontSizeXLarge
            font.weight: Ui.fontWeightMedium
            anchors.verticalCenter: parent.verticalCenter
        }
        Loader {
            anchors.left: titleText.right
            anchors.leftMargin: Ui.spacingL
            anchors.verticalCenter: parent.verticalCenter
            sourceComponent: root.headerExtra
        }
        Row {
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            spacing: 2
            DIconButton { icon: "chevron_left"; variant: "tonal"; visible: root.showArrows && view.contentWidth > view.width; enabled: !view.atXBeginning; tooltip: "Previous"; onClicked: view.flick(2400, 0) }
            DIconButton { icon: "chevron_right"; variant: "tonal"; visible: root.showArrows && view.contentWidth > view.width; enabled: !view.atXEnd; tooltip: "Next"; onClicked: view.flick(-2400, 0) }
            Item { width: Ui.spacingS - 2; height: 1; visible: root.showMore }
            DButton {
                visible: root.showMore
                variant: "tonal"
                text: "More"
                buttonHeight: Ui.buttonHeightXS
                anchors.verticalCenter: parent.verticalCenter
                onClicked: root.moreClicked()
            }
        }
    }
    ListView {
        id: view
        anchors.top: head.bottom
        anchors.topMargin: Ui.spacingM
        width: parent.width
        height: root.itemHeight
        orientation: ListView.Horizontal
        spacing: Ui.spacingL
        clip: true
        snapMode: ListView.SnapToItem
        boundsBehavior: Flickable.StopAtBounds
        flickDeceleration: 4000
        highlightRangeMode: ListView.NoHighlightRange
    }
}
