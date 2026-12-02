import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// A streaming playlist as Roon's wide card: the playlist art under a scrim, a "PLAYLIST" tag with
// the service mark, the name, and a play button. Text sits on the photo, so it stays white in
// light and dark.
Item {
    id: root
    property string imageKey
    property string title
    property string service: "tidal"
    property string menuOid
    property bool selectMode: false
    property bool picked: false
    signal clicked
    signal ctrlClicked
    signal playClicked

    implicitWidth: Kirigami.Units.gridUnit * 18
    implicitHeight: Math.round(width * 0.62)

    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        onPressed: hold.consumed = false
        onClicked: mouse => { if (hold.consumed) return; if (mouse.modifiers & Qt.ControlModifier) root.ctrlClicked(); else root.clicked(); }
    }
    ContextTrigger { id: hold; menuKind: "playlist"; menuOid: root.menuOid; menuHint: ({ title: root.title, image: root.imageKey }) }
    CoverImage {
        id: art
        anchors.fill: parent
        imageKey: root.imageKey
        requestSize: 640
        radius: Kirigami.Units.cornerRadius * 2
        fallbackIcon: "view-media-playlist"
    }
    Rectangle {
        anchors.fill: parent
        radius: art.radius
        gradient: Gradient {
            GradientStop { position: 0.0; color: Qt.rgba(0, 0, 0, 0.55) }
            GradientStop { position: 0.6; color: Qt.rgba(0, 0, 0, 0.35) }
            GradientStop { position: 1.0; color: Qt.rgba(0, 0, 0, 0.62) }
        }
    }
    Rectangle {
        anchors.fill: parent
        radius: art.radius
        color: "white"
        opacity: hover.hovered ? 0.08 : 0
    }
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Kirigami.Units.largeSpacing
        spacing: Kirigami.Units.smallSpacing
        RowLayout {
            spacing: Kirigami.Units.smallSpacing
            ServiceMark { service: root.service; size: Kirigami.Units.gridUnit * 0.9; color: "white" }
            Controls.Label {
                text: "PLAYLIST"
                color: "white"
                font.pointSize: Ui.smallFont.pointSize
                font.weight: Font.DemiBold
                font.letterSpacing: 0.8
            }
        }
        Controls.Label {
            Layout.fillWidth: true
            Layout.fillHeight: true
            text: root.title
            color: "white"
            font.pointSize: Kirigami.Theme.defaultFont.pointSize * 1.3
            font.weight: Font.DemiBold
            wrapMode: Text.Wrap
            elide: Text.ElideRight
            maximumLineCount: 3
            verticalAlignment: Text.AlignTop
        }
        Controls.RoundButton {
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
