import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// The signal path light as a button: the light for Roon.signalPath.tone, with the quality's name beside it when
// `showLabel` (next to the zone and next to the times, where the format is), its tooltip, and a click that opens the popup
// unless Roon says the path isn't clickable (off).
Controls.ToolButton {
    id: root
    readonly property var sp: Roon.signalPath || ({})
    readonly property bool clickable: !!sp.clickable
    property bool showLabel: false
    signal openPopup

    flat: true
    hoverEnabled: clickable
    focusPolicy: clickable ? Qt.StrongFocus : Qt.NoFocus
    text: ""   // org.kde.desktop paints a ToolButton's text even under a custom contentItem
    Accessible.name: sp.tooltip ? "Signal path: " + sp.tooltip : "Signal path"
    display: Controls.AbstractButton.IconOnly
    leftPadding: Kirigami.Units.smallSpacing + 2
    rightPadding: showLabel ? Kirigami.Units.largeSpacing - 2 : Kirigami.Units.smallSpacing + 2
    contentItem: RowLayout {
        spacing: Kirigami.Units.smallSpacing
        SignalDot {
            Layout.alignment: Qt.AlignVCenter
            size: Kirigami.Units.iconSizes.smallMedium
            tone: root.sp.tone || "off"
        }
        Controls.Label {
            Layout.alignment: Qt.AlignVCenter
            visible: root.showLabel && text !== ""
            text: root.sp.label || ""
            elide: Text.ElideRight
            color: Kirigami.Theme.textColor
        }
    }
    Controls.ToolTip.visible: ClientOptions.tooltips && (tip.hovered && !!root.sp.tooltip)
    Controls.ToolTip.text: root.sp.tooltip || ""
    Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
    HoverHandler { id: tip }
    onClicked: if (clickable) openPopup()
}
