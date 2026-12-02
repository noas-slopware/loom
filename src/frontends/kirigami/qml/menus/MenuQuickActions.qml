import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's three quick-action tiles (`trackMenu.menu.quick`): "Add to library" / "Remove from library", "Add to
// playlist", "Add to Listen Later" / "Remove from Listen Later" (or "Add to tag" with Listen Later off). Labels come
// from loomd as Roon writes them; a tile that doesn't apply is greyed (`enabled`), one that is on is drawn
// pressed in (`selected`). Always three tiles, so the row doesn't jump between kinds.
RowLayout {
    id: root
    property var quick: []
    signal chosen(string id)

    spacing: Kirigami.Units.smallSpacing

    Repeater {
        model: root.quick
        delegate: Controls.AbstractButton {
            id: tile
            required property var modelData
            readonly property string tid: String(modelData.id || "")
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            Layout.alignment: Qt.AlignTop
            enabled: !!modelData.enabled
            checkable: false
            hoverEnabled: true
            text: modelData.label || ""
            Accessible.name: text
            Accessible.role: Accessible.Button
            implicitHeight: Math.max(Kirigami.Units.gridUnit * 4, tileCol.implicitHeight + Kirigami.Units.largeSpacing * 2)
            icon.name: tile.tid === "library" ? (modelData.selected ? "bookmark-remove" : "bookmark-new")
                     : tile.tid === "playlist" ? "media-playlist-append" : tile.tid === "tag" ? "tag" : "clock"
            Controls.ToolTip.visible: ClientOptions.tooltips && (hovered && !touchTip)
            Controls.ToolTip.text: text
            Controls.ToolTip.delay: Kirigami.Units.toolTipDelay
            readonly property bool touchTip: Kirigami.Settings.isMobile
            background: Rectangle {
                radius: Kirigami.Units.cornerRadius
                color: tile.modelData.selected ? Qt.alpha(Kirigami.Theme.highlightColor, tile.down ? 0.3 : 0.16)
                     : tile.down ? Qt.alpha(Kirigami.Theme.textColor, 0.16) : tile.hovered ? Qt.alpha(Kirigami.Theme.textColor, 0.08) : "transparent"
                border.width: 1
                border.color: tile.modelData.selected ? Kirigami.Theme.highlightColor : Qt.alpha(Kirigami.Theme.textColor, 0.2)
            }
            contentItem: ColumnLayout {
                id: tileCol
                spacing: Kirigami.Units.smallSpacing
                Kirigami.Icon {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.preferredWidth: Kirigami.Units.iconSizes.smallMedium
                    Layout.preferredHeight: Kirigami.Units.iconSizes.smallMedium
                    source: tile.icon.name
                    color: tile.modelData.selected ? Kirigami.Theme.highlightColor : Kirigami.Theme.textColor
                    opacity: tile.enabled ? 1 : 0.4
                }
                Controls.Label {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                    text: tile.text
                    font: Ui.smallFont
                    color: Kirigami.Theme.textColor
                    opacity: tile.enabled ? 1 : 0.4
                }
            }
            onClicked: root.chosen(tile.tid)
        }
    }
}
