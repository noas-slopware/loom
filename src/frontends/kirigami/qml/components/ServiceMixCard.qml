import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// A TIDAL mix (Roon's mix card): square mosaic art with the play button on it, the mix name and
// "A, B, C, and more" from its sample artists. Tapping opens it; the play button plays it.
Item {
    id: root
    property string imageKey
    property string title
    property string subtitle
    property string menuOid
    property bool selectMode: false
    property bool picked: false
    signal clicked
    signal ctrlClicked
    signal playClicked

    implicitWidth: Kirigami.Units.gridUnit * 10
    implicitHeight: cover.height + Kirigami.Units.smallSpacing + texts.implicitHeight

    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        onPressed: hold.consumed = false
        onClicked: mouse => { if (hold.consumed) return; if (mouse.modifiers & Qt.ControlModifier) root.ctrlClicked(); else root.clicked(); }
    }
    ContextTrigger { id: hold; menuKind: "playlist"; menuOid: root.menuOid; menuHint: ({ title: root.title, subtitle: root.subtitle, image: root.imageKey }) }
    CoverImage {
        id: cover
        width: parent.width
        height: width
        imageKey: root.imageKey
        requestSize: 480
        radius: Kirigami.Units.cornerRadius * 2
        fallbackIcon: "view-media-playlist"
        Rectangle {
            anchors.fill: parent
            radius: parent.radius
            color: Kirigami.Theme.textColor
            opacity: hover.hovered ? 0.06 : 0
        }
        Controls.RoundButton {
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: Kirigami.Units.smallSpacing
            highlighted: true
            icon.name: "media-playback-start"
            text: "Play " + root.title
            display: Controls.AbstractButton.IconOnly
            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
            Controls.ToolTip.text: text
            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            onClicked: root.playClicked()
        }
    }
    ColumnLayout {
        id: texts
        anchors.top: cover.bottom
        anchors.topMargin: Kirigami.Units.smallSpacing
        width: parent.width
        spacing: 0
        Controls.Label {
            Layout.fillWidth: true
            text: root.title
            elide: Text.ElideRight
            font.weight: Font.DemiBold
        }
        Controls.Label {
            Layout.fillWidth: true
            visible: root.subtitle !== ""
            text: root.subtitle
            color: Kirigami.Theme.disabledTextColor
            font: Ui.smallFont
            wrapMode: Text.Wrap
            maximumLineCount: 2
            elide: Text.ElideRight
        }
    }
    // Selection (the view-all pages): a ticked card shows a check, Ctrl+click ticks.
    Rectangle {
        visible: root.selectMode
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.margins: Kirigami.Units.smallSpacing
        width: Kirigami.Units.iconSizes.smallMedium + Kirigami.Units.smallSpacing
        height: width
        radius: width / 2
        color: root.picked ? Kirigami.Theme.highlightColor : Qt.rgba(0, 0, 0, 0.45)
        border.color: "white"
        border.width: 1
        Kirigami.Icon {
            visible: root.picked
            anchors.centerIn: parent
            width: Kirigami.Units.iconSizes.small
            height: width
            source: "checkmark"
            color: Kirigami.Theme.highlightedTextColor
            isMask: true
        }
    }
    HoverHandler { id: hover }
}
