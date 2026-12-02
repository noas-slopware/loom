import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import LoomKirigami

// Roon's preset menus: `menu_dsp_engine` (MUSE presets) and `menu_parametric_equalizer` (EQ presets).
// One row per preset (tap loads it), a "⋮" on each row opening its edit dialog (rename, Delete), and the
// footer row ("Save preset as...", "Save EQ as..."). The caller says what each does.
SheetMenu {
    id: root
    property var presets: []
    property string footerText: "Save preset as..."
    property string emptyText: ""
    signal load(var preset)
    signal edit(var preset)
    signal footer()

    Repeater {
        model: root.presets || []
        delegate: Controls.MenuItem {
            id: row
            required property var modelData
            text: modelData.name || ""
            onTriggered: root.load(modelData)
            contentItem: RowLayout {
                spacing: Kirigami.Units.smallSpacing
                Controls.Label { Layout.fillWidth: true; text: row.text; elide: Text.ElideRight }
                Controls.ToolButton {
                    icon.name: "overflow-menu"
                    text: "Edit"
                    display: Controls.AbstractButton.IconOnly
                    Controls.ToolTip.visible: ClientOptions.tooltips && hovered
                    Controls.ToolTip.text: "Rename or delete"
                    onClicked: { root.dismiss(); root.edit(row.modelData); }
                }
            }
        }
    }
    Controls.MenuItem {
        visible: root.emptyText !== "" && (root.presets || []).length === 0
        height: visible ? implicitHeight : 0
        enabled: false
        text: root.emptyText
    }
    Controls.MenuSeparator {}
    Controls.MenuItem {
        text: root.footerText
        icon.name: "document-save-as"
        onTriggered: root.footer()
    }
}
