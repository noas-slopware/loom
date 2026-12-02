import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's pinned title bar line (DT-130): the page's name slides into the top bar once the page header has
// scrolled away, and a click glides the page back to the top (album_detail.scroll_to_top,
// tag_detail.title, mix_detail.daily_mix with its small caps kicker "Daily Mix", ...).
// Use it as a page's titleDelegate: titleDelegate: Component { PinnedTitle { flickable: page.flickable; title: page.title } }
Item {
    id: root
    property Flickable flickable: null
    property string title
    property string kicker                 // small caps line above the name ("Daily Mix")
    property real threshold: Kirigami.Units.gridUnit * 7
    readonly property bool shown: !!flickable && (flickable.contentY - flickable.originY) > threshold

    implicitHeight: Kirigami.Units.gridUnit * 2
    implicitWidth: label.implicitWidth + Kirigami.Units.largeSpacing * 2
    Layout.fillWidth: true
    Layout.fillHeight: true

    function glide() {
        if (!flickable)
            return;
        anim.stop();
        anim.from = flickable.contentY;
        anim.to = flickable.originY;
        anim.start();
    }
    NumberAnimation {
        id: anim
        target: root.flickable
        property: "contentY"
        duration: Kirigami.Units.longDuration
        easing.type: Easing.OutCubic
    }

    Controls.AbstractButton {
        id: button
        anchors.fill: parent
        enabled: root.shown
        opacity: root.shown ? 1 : 0
        visible: opacity > 0
        text: root.title
        Behavior on opacity { NumberAnimation { duration: Kirigami.Units.shortDuration } }
        Accessible.name: "Scroll to top: " + root.title
        Controls.ToolTip.visible: ClientOptions.tooltips && hovered
        Controls.ToolTip.text: "Back to top"
        Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
        onClicked: root.glide()
        contentItem: ColumnLayout {
            spacing: 0
            Item { Layout.fillHeight: true }
            Controls.Label {
                visible: root.kicker !== ""
                Layout.fillWidth: true
                text: root.kicker.toUpperCase()
                color: Kirigami.Theme.disabledTextColor
                font.pointSize: Ui.smallFont.pointSize
                font.weight: Font.Bold
                font.letterSpacing: 0.8
                elide: Text.ElideRight
            }
            Controls.Label {
                id: label
                Layout.fillWidth: true
                text: root.title
                font.weight: Font.DemiBold
                elide: Text.ElideRight
            }
            Item { Layout.fillHeight: true }
        }
    }
}
