import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// One applied Focus value on My Albums, as Roon draws it: "+ 25 Most played ✕". The + (include)
// flips to − (leave out) when clicked, the ✕ takes the value off again. Values with no "leave
// out" side in Roon's criteria (Duplicates, Hidden, track and disc counts) have no flip.
Rectangle {
    id: root
    property string text
    property bool exclude: false
    property bool canExclude: true
    signal toggled
    signal removed

    readonly property color tone: exclude ? Kirigami.Theme.negativeTextColor
                                         : Kirigami.ColorUtils.linearInterpolation(Kirigami.Theme.highlightColor, Kirigami.Theme.textColor, 0.3)
    implicitHeight: Kirigami.Units.gridUnit * 1.9
    implicitWidth: row.implicitWidth + Kirigami.Units.smallSpacing * 2
    radius: height / 2
    color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, tone, 0.16)
    border.width: 1
    border.color: Kirigami.ColorUtils.tintWithAlpha(Kirigami.Theme.backgroundColor, tone, 0.5)

    RowLayout {
        id: row
        anchors.verticalCenter: parent.verticalCenter
        x: Kirigami.Units.smallSpacing
        height: parent.height
        spacing: Kirigami.Units.smallSpacing

        Controls.AbstractButton {
            id: flip
            Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
            Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
            Layout.alignment: Qt.AlignVCenter
            enabled: root.canExclude
            text: root.exclude ? "Include again" : "Leave out"
            Controls.ToolTip.visible: ClientOptions.tooltips && (hovered && root.canExclude)
            Controls.ToolTip.text: text
            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            hoverEnabled: true
            onClicked: root.toggled()
            contentItem: Kirigami.Icon {
                source: root.exclude ? "list-remove" : "list-add"
                color: root.tone
                isMask: true
            }
            background: null
        }
        Controls.Label {
            Layout.alignment: Qt.AlignVCenter
            text: root.text
            font.weight: Font.DemiBold
            font.strikeout: false
        }
        Controls.AbstractButton {
            Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
            Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
            Layout.alignment: Qt.AlignVCenter
            text: "Remove"
            hoverEnabled: true
            Controls.ToolTip.visible: ClientOptions.tooltips && hovered
            Controls.ToolTip.text: text
            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            onClicked: root.removed()
            contentItem: Kirigami.Icon {
                source: "window-close-symbolic"
                color: Kirigami.Theme.textColor
                isMask: true
            }
            background: null
        }
    }
}
