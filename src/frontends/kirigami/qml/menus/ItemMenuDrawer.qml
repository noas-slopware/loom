import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.kirigamiaddons.components as Components
import LoomKirigami

// The item menu on phones: a bottom sheet with the same content as the desktop menu (Roon's header with the
// heart, the three tiles, then the entries in Roon's order), rows at touch size.
Components.BottomDrawer {
    id: drawer
    property var t: ({})
    property var menuData: ({})
    property bool ready: false
    property string kind: "track"
    property var entries: []
    signal entryTriggered(var entry)
    signal quickChosen(string id)
    signal heartClicked

    modal: true

    headerContentItem: MenuHeader {
        header: drawer.menuData.header || ({})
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
                visible: drawer.ready && (drawer.menuData.quick || []).length > 0
                Layout.fillWidth: true
                Layout.margins: Kirigami.Units.largeSpacing
                quick: drawer.menuData.quick || []
                onChosen: id => { drawer.close(); drawer.quickChosen(id); }
            }
            Controls.BusyIndicator {
                visible: !drawer.ready
                running: visible
                Layout.alignment: Qt.AlignHCenter
                Layout.margins: Kirigami.Units.largeSpacing
            }
            Kirigami.Separator { Layout.fillWidth: true }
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
                            text: ld.modelData.label || ""
                            enabled: ld.modelData.enabled !== false
                            highlighted: !!ld.modelData.checked
                            icon.name: ld.modelData.checkable && ld.modelData.checked ? "checkmark" : (ld.modelData.icon || "")
                            icon.color: Kirigami.Theme.textColor
                            Controls.ToolTip.visible: ClientOptions.tooltips && (pressed && !!ld.modelData.description)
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
