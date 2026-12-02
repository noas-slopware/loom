import QtQuick
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami
import LoomKirigami

// The signal path light as a button (left of Previous): the dot for Roon.signalPath.tone, its
// tooltip, and a click that opens the popup unless Roon says the path isn't clickable (off).
Controls.ToolButton {
    id: root
    readonly property var sp: Roon.signalPath || ({})
    readonly property bool clickable: !!sp.clickable
    signal openPopup

    flat: true
    hoverEnabled: clickable
    focusPolicy: clickable ? Qt.StrongFocus : Qt.NoFocus
    text: sp.tooltip ? "Signal path: " + sp.tooltip : "Signal path"
    display: Controls.AbstractButton.IconOnly
    padding: Kirigami.Units.smallSpacing
    contentItem: Item {
        implicitWidth: Kirigami.Units.iconSizes.smallMedium + 6
        implicitHeight: Kirigami.Units.iconSizes.smallMedium + 6
        SignalDot {
            anchors.centerIn: parent
            size: Kirigami.Units.iconSizes.smallMedium + 6
            tone: root.sp.tone || "off"
        }
    }
    Controls.ToolTip.visible: ClientOptions.tooltips && (tip.hovered && !!root.sp.tooltip)
    Controls.ToolTip.text: root.sp.tooltip || ""
    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
    HoverHandler { id: tip }
    onClicked: if (clickable) openPopup()
}
