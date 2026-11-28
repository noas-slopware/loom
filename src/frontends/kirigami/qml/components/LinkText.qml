import QtQuick
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami
import LoomKirigami

// Plain text that is one link (a title that opens its album): link colour + underline on hover,
// pointing hand. href: loom://album/<key> etc. (routed through Router), or empty for no link.
// Elides like any Label.
Controls.Label {
    id: root
    property string href
    property bool routed: true
    property color baseColor: Kirigami.Theme.textColor
    readonly property bool linked: href !== ""
    signal activated
    elide: Text.ElideRight
    color: area.containsMouse && linked ? Kirigami.Theme.linkColor : root.baseColor
    font.underline: area.containsMouse && linked
    MouseArea {
        id: area
        anchors.fill: parent
        enabled: root.linked
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: {
            root.activated();
            if (root.routed)
                Router.open(root.href);
        }
    }
}
