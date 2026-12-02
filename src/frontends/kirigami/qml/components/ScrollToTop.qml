import QtQuick
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami
import LoomKirigami

// "Back to top" floating button (DMS Main.qml scrollTopBtn): appears once the flickable is
// scrolled more than 360 px, honours Settings > "Show scroll-to-top button" (prefs.showScrollToTop),
// and glides back to the top. Main places one over every page; flickable = the page's own.
Controls.RoundButton {
    id: root
    property Flickable flickable: null
    readonly property bool shown: Roon.prefs.showScrollToTop !== false
        && !!flickable && flickable.visible
        && (flickable.contentY - flickable.originY) > 360

    icon.name: "go-top"
    display: Controls.AbstractButton.IconOnly
    highlighted: true
    implicitWidth: Kirigami.Units.gridUnit * 2.5
    implicitHeight: implicitWidth
    text: "Back to top"
    visible: shown
    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
    Controls.ToolTip.text: text
    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
    onClicked: {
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
}
