import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami
import "ZoneIcons.js" as ZoneIcons

// Roon's "Zone icons" popup (popup_zone_icon_picker): the default tile ("Default icon") and Roon's 58 custom zone icon
// keys; a tap sets the zone's icon (`zoneIcon {key}`) and closes. Roon's own artwork is not shipped with Loom, so each
// tile shows the closest Breeze icon and a caption naming the key.
SheetDialog {
    id: root
    readonly property string currentKey: (Roon.zoneSetup && Roon.zoneSetup.zone && Roon.zoneSetup.zone.iconKey) || "default"
    readonly property var icons: ZoneIcons.icons

    title: "Zone icons"
    preferredWidth: Kirigami.Units.gridUnit * 30
    padding: Kirigami.Units.largeSpacing
    standardButtons: Kirigami.Dialog.NoButton

    GridLayout {
        columns: Math.max(3, Math.floor((root.width - 2 * root.padding) / (Kirigami.Units.gridUnit * 5.5)))
        columnSpacing: Kirigami.Units.smallSpacing
        rowSpacing: Kirigami.Units.smallSpacing
        Repeater {
            model: root.icons
            delegate: Controls.ItemDelegate {
                id: tile
                required property var modelData
                Layout.fillWidth: true
                Layout.preferredHeight: Kirigami.Units.gridUnit * 4.5
                highlighted: root.currentKey === modelData[0]
                Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                Controls.ToolTip.text: modelData[2]
                Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
                contentItem: ColumnLayout {
                    spacing: Kirigami.Units.smallSpacing
                    Kirigami.Icon {
                        Layout.alignment: Qt.AlignHCenter
                        Layout.preferredWidth: Kirigami.Units.iconSizes.medium
                        Layout.preferredHeight: Kirigami.Units.iconSizes.medium
                        source: tile.modelData[1]
                    }
                    Controls.Label {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        text: tile.modelData[2]
                        elide: Text.ElideRight
                        font: Ui.smallFont
                        color: tile.highlighted ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.textColor
                    }
                }
                onClicked: { Roon.muse("zoneIcon", { key: modelData[0] }); root.close(); }
            }
        }
    }
}
