import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.components as Components
import LoomKirigami

// The ⋯ menu on phones: a bottom drawer with the same content as the desktop menu.
Components.BottomDrawer {
    id: drawer
    property var t: ({})
    property string kind: "track"
    property var entries: []
    signal entryTriggered(var entry)
    signal quickChosen(string action)
    signal heartClicked

    modal: true

    headerContentItem: MenuHeader {
        t: drawer.t
        kind: drawer.kind
        onHeartClicked: { drawer.close(); drawer.heartClicked(); }
    }

    Controls.ScrollView {
        id: scroll
        implicitHeight: col.implicitHeight
        contentWidth: availableWidth
        ColumnLayout {
            id: col
            width: scroll.availableWidth
            spacing: 0
            MenuQuickActions {
                visible: drawer.kind !== "queueAll"
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.largeSpacing
                t: drawer.t
                kind: drawer.kind
                onChosen: action => { drawer.close(); drawer.quickChosen(action); }
            }
            Kirigami.Separator { Layout.fillWidth: true; visible: drawer.kind !== "queueAll" }
            Repeater {
                model: drawer.entries
                delegate: Loader {
                    id: ld
                    required property var modelData
                    Layout.fillWidth: true
                    sourceComponent: modelData.separator ? rule : (modelData.header ? head : row)
                    Component {
                        id: row
                        Controls.ItemDelegate {
                            text: ld.modelData.text || ""
                            highlighted: !!ld.modelData.checked
                            icon.name: ld.modelData.image ? "" : (ld.modelData.checkable && ld.modelData.checked ? "checkmark" : (ld.modelData.icon || ""))
                            icon.source: ld.modelData.image ? Roon.artUrl(ld.modelData.image, 64, "1by1") : ""
                            icon.color: ld.modelData.image ? "transparent" : Kirigami.Theme.textColor
                            Controls.ToolTip.visible: pressed && !!ld.modelData.description
                            Controls.ToolTip.text: ld.modelData.description || ""
                            onClicked: { drawer.close(); drawer.entryTriggered(ld.modelData); }
                        }
                    }
                    Component {
                        id: head
                        Kirigami.ListSectionHeader { text: ld.modelData.header || "" }
                    }
                    Component {
                        id: rule
                        Kirigami.Separator { }
                    }
                }
            }
        }
    }
}
