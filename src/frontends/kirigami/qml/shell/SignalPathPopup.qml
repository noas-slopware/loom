import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.components as Components
import LoomKirigami

// The popup behind the signal path light. Desktop: a Controls.Popup above the light. Phone
// (compact): the toolkit's bottom drawer. Both hold SignalPathContent.
Item {
    id: host
    property bool compact: false
    property Item anchorItem: null

    function openAt(anchor) {
        anchorItem = anchor || null;
        if (compact)
            drawer.open();
        else
            popup.open();
    }
    function close() { popup.close(); drawer.close(); }

    Controls.Popup {
        id: popup
        parent: Controls.Overlay.overlay
        readonly property Item overlay: Controls.Overlay.overlay
        width: overlay ? Math.min(overlay.width - Kirigami.Units.largeSpacing * 2, Kirigami.Units.gridUnit * 24) : Kirigami.Units.gridUnit * 24
        height: Math.min(implicitHeight, overlay ? overlay.height * 0.7 : 500)
        x: {
            if (!overlay) return 0;
            if (!host.anchorItem) return (overlay.width - width) / 2;
            const p = host.anchorItem.mapToItem(overlay, 0, 0);
            return Math.max(Kirigami.Units.smallSpacing, Math.min(overlay.width - width - Kirigami.Units.smallSpacing, p.x));
        }
        y: {
            if (!overlay) return 0;
            const p = host.anchorItem ? host.anchorItem.mapToItem(overlay, 0, 0) : Qt.point(0, overlay.height);
            return Math.max(Kirigami.Units.smallSpacing, p.y - height - Kirigami.Units.smallSpacing);
        }
        padding: Kirigami.Units.largeSpacing
        modal: false
        focus: true
        closePolicy: Controls.Popup.CloseOnEscape | Controls.Popup.CloseOnPressOutside
        contentItem: Controls.ScrollView {
            id: scroll
            implicitHeight: content.implicitHeight
            contentWidth: availableWidth
            Controls.ScrollBar.horizontal.policy: Controls.ScrollBar.AlwaysOff
            SignalPathContent {
                id: content
                width: scroll.availableWidth
            }
        }
    }

    Components.BottomDrawer {
        id: drawer
        modal: true
        headerContentItem: Kirigami.Heading {
            level: 3
            text: Roon.signalPath.label ? "Signal path: " + Roon.signalPath.label : "Signal path"
            wrapMode: Text.Wrap
        }
        Controls.ScrollView {
            id: dScroll
            implicitHeight: Math.min(dContent.implicitHeight + Kirigami.Units.largeSpacing * 2, (host.parent ? host.parent.height : 800) * 0.6)
            contentWidth: availableWidth
            Controls.ScrollBar.horizontal.policy: Controls.ScrollBar.AlwaysOff
            SignalPathContent {
                id: dContent
                showTitle: false
                x: Kirigami.Units.largeSpacing
                width: dScroll.availableWidth - Kirigami.Units.largeSpacing * 2
            }
        }
    }
}
